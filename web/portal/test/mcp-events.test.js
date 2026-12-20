// MCP 2026-07-28 (no initialize: each request carries its version and the
// client's capabilities in _meta) and the Events extension (SEP-3415):
// board.activity, by poll and by stream, beside the 2025 versions
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, request, signedIn, person } from "./helpers.js";
import { toolToken } from "./oauth-helpers.js";
beforeEach(wipe);
const V = "2026-07-28";
let n = 0;
function modern(tok, method, params = {}, { version = V, header = version, envOver = {}, meta = {} } = {}) {
  const h = { "content-type": "application/json", accept: "application/json, text/event-stream", authorization: "Bearer " + tok, Origin: "", "mcp-protocol-version": header, "mcp-method": method };
  if (params.name) h["mcp-name"] = params.name;
  const m = { "io.modelcontextprotocol/protocolVersion": version, "io.modelcontextprotocol/clientInfo": { name: "test", version: "1" }, "io.modelcontextprotocol/clientCapabilities": {}, ...meta };
  return call("/board/mcp", { method: "POST", headers: h, envOver, body: JSON.stringify({ jsonrpc: "2.0", id: ++n, method, params: { ...params, _meta: m } }) });
}
const comment = (rid, pid, body, at = Date.now()) => env.DB.prepare("INSERT INTO comments (request_id, person_id, body, created_at) VALUES (?, ?, ?, ?)").bind(rid, pid, body, at).run();
async function devWithItem() {
  const [d, did] = await signedIn("tarik", { github: "tarikbc" });
  const tok = await toolToken(d);
  const id = await request({ status: "accepted", title: "A photo viewer" });
  await env.DB.prepare("INSERT INTO interest (request_id, person_id, created_at) VALUES (?, ?, 0)").bind(id, did).run();
  return { tok, id, ana: await person("ana") };
}

describe("MCP 2026-07-28", () => {
  it("answers server/discover with the versions, the tools and the events extension", async () => {
    const [d] = await signedIn("tarik", { github: "tarikbc" });
    const r = await (await modern(await toolToken(d), "server/discover")).json();
    expect(r.result.resultType).toBe("complete");
    expect(r.result.supportedVersions).toEqual(expect.arrayContaining([V, "2025-06-18"]));
    expect(r.result.capabilities.tools).toBeTruthy();
    expect(r.result.capabilities.extensions["io.modelcontextprotocol/events"]).toEqual({});
    expect(r.result.cacheScope).toBe("private");
    expect(r.result._meta["io.modelcontextprotocol/serverInfo"].name).toBe("zyperos-board");
  });
  it("refuses a header that does not match, a version it does not speak, and missing capabilities", async () => {
    const [d] = await signedIn("tarik", { github: "tarikbc" });
    const tok = await toolToken(d);
    const a = await modern(tok, "tools/list", {}, { header: "2025-06-18" });
    expect(a.status).toBe(400); expect((await a.json()).error.code).toBe(-32020);
    const b = await modern(tok, "tools/list", {}, { version: "1900-01-01" });
    expect(b.status).toBe(400);
    const be = (await b.json()).error;
    expect(be.code).toBe(-32022); expect(be.data.supported).toContain(V); expect(be.data.requested).toBe("1900-01-01");
    const c = await modern(tok, "tools/list", {}, { meta: { "io.modelcontextprotocol/clientCapabilities": undefined } });
    expect(c.status).toBe(400); expect((await c.json()).error.code).toBe(-32602);
  });
  it("lists and calls tools with no handshake, each result complete", async () => {
    const { tok } = await devWithItem();
    const l = await (await modern(tok, "tools/list")).json();
    expect(l.result.resultType).toBe("complete");
    expect(l.result.tools.map(t => t.name)).toContain("activity");
    const c = await (await modern(tok, "tools/call", { name: "activity", arguments: {} })).json();
    expect(c.result.resultType).toBe("complete");
    expect(c.result.structuredContent.items).toBeDefined();
  });
});

describe("the events extension", () => {
  it("lists board.activity, by poll and by push", async () => {
    const { tok } = await devWithItem();
    const r = await (await modern(tok, "events/list")).json();
    const e = r.result.events.find(x => x.name === "board.activity");
    expect(e.delivery).toEqual(expect.arrayContaining(["poll", "push"]));
    expect(e.payloadSchema.properties.kind).toBeTruthy();
  });
  it("polls: nothing from now, then what others did, once; an unknown event is NotFound", async () => {
    const { tok, id, ana } = await devWithItem();
    const ENV = { envOver: { MCP_EVENTS_SETTLE_MS: "0" } };
    const first = (await (await modern(tok, "events/poll", { name: "board.activity", arguments: {}, cursor: null }, ENV)).json()).result;
    expect(first.events).toEqual([]);
    expect(typeof first.cursor).toBe("string");
    await new Promise(r => setTimeout(r, 5));
    await comment(id, ana, "I can test it on my Brick.\nMore");
    const next = (await (await modern(tok, "events/poll", { name: "board.activity", arguments: {}, cursor: first.cursor }, ENV)).json()).result;
    expect(next.events).toHaveLength(1);
    expect(next.events[0]).toMatchObject({ name: "board.activity", data: { itemId: id, kind: "comment", who: "ana", text: "I can test it on my Brick." } });
    expect(typeof next.events[0].eventId).toBe("string");
    expect(next.hasMore).toBe(false);
    expect(next.nextPollMs).toBeGreaterThan(0);
    const again = (await (await modern(tok, "events/poll", { name: "board.activity", arguments: {}, cursor: next.cursor }, ENV)).json()).result;
    expect(again.events).toEqual([]);
    const bad = await (await modern(tok, "events/poll", { name: "no.such", arguments: {}, cursor: null })).json();
    expect(bad.error.code).toBe(-32023);
  });
  it("streams: active first, an event as it happens, heartbeats, and a clean end", async () => {
    const { tok, id, ana } = await devWithItem();
    const r = await modern(tok, "events/stream", { name: "board.activity", arguments: {}, cursor: null, heartbeatMs: 100 },
      { envOver: { MCP_EVENTS_SETTLE_MS: "0", MCP_EVENTS_TICK_MS: "50", MCP_STREAM_MS: "800", MCP_HEARTBEAT_MIN_MS: "50" } });
    expect(r.headers.get("content-type")).toContain("text/event-stream");
    const reader = r.body.getReader(), dec = new TextDecoder();
    let buf = "", msgs = [], added = false;
    for (;;) {
      const { done, value } = await reader.read();
      if (done) break;
      buf += dec.decode(value, { stream: true });
      let i;
      while ((i = buf.indexOf("\n\n")) >= 0) {
        const ev = buf.slice(0, i); buf = buf.slice(i + 2);
        const line = ev.split("\n").find(l => l.startsWith("data: "));
        if (line) msgs.push(JSON.parse(line.slice(6)));
      }
      if (!added && msgs.some(m => m.method === "notifications/events/active")) { added = true; await comment(id, ana, "Streamed comment"); }
    }
    expect(msgs[0].method).toBe("notifications/events/active");
    expect(msgs[0].params._meta["io.modelcontextprotocol/subscriptionId"]).toBeDefined();
    const ev = msgs.find(m => m.method === "notifications/events/event");
    expect(ev.params).toMatchObject({ name: "board.activity", data: { kind: "comment", text: "Streamed comment" } });
    expect(typeof ev.params.cursor).toBe("string");
    expect(msgs.some(m => m.method === "notifications/events/heartbeat")).toBe(true);
    expect(msgs.at(-1).result.resultType).toBe("complete");
  });
  it("leaves the 2025 handshake as it was", async () => {
    const [d] = await signedIn("tarik", { github: "tarikbc" });
    const tok = await toolToken(d);
    const r = await call("/board/mcp", { method: "POST", headers: { "content-type": "application/json", accept: "application/json, text/event-stream", authorization: "Bearer " + tok, Origin: "" },
      body: JSON.stringify({ jsonrpc: "2.0", id: 1, method: "initialize", params: { protocolVersion: "2025-06-18", capabilities: {}, clientInfo: { name: "t", version: "1" } } }) });
    expect((await r.json()).result.protocolVersion).toBe("2025-06-18");
  });
  it("allows 3 open streams a person; a 4th is ResourceExhausted", async () => {
    const { tok } = await devWithItem();
    const ENV = { envOver: { MCP_EVENTS_TICK_MS: "50", MCP_STREAM_MS: "3000" } };
    const open = [];
    for (let i = 0; i < 3; i++) {
      const r = await modern(tok, "events/stream", { name: "board.activity", arguments: {}, cursor: null }, ENV);
      expect(r.headers.get("content-type")).toContain("text/event-stream");
      open.push(r);
    }
    const fourth = await (await modern(tok, "events/stream", { name: "board.activity", arguments: {}, cursor: null }, ENV)).json();
    expect(fourth.error.code).toBe(-32025);
    expect(fourth.error.data.limit).toBe(3);
    for (const r of open) await r.body.cancel();
  });
});

