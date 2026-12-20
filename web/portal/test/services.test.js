// Tools act through the website's own handlers, as their person (src/mcp/act.js).
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, person, request } from "./helpers.js";
import { act } from "../src/mcp/act.js";
import * as claims from "../src/claims.js";
import * as maint from "../src/maint.js";
import { postComment } from "../src/comments.js";

const ctx = { waitUntil() {} };
beforeEach(wipe);
const events = id => env.DB.prepare("SELECT text FROM events WHERE request_id = ? ORDER BY id").bind(id).all().then(r => r.results.map(e => e.text));

describe("acting as a person", () => {
  it("runs the website's handler as that person, and the history says which tool", async () => {
    const [, d] = await signedIn("dev", { github: "dev1" });
    const id = await request({ status: "accepted" });
    const r = await act(env, ctx, d, "Claude Code", (req, e, c) => claims.claim(req, e, c, id), `/board/${id}/claim`, {});
    expect(r.ok).toBe(true);
    // The tool's name sits beside the history line, not in its words
    const ev = await env.DB.prepare("SELECT text, via FROM events WHERE request_id = ? AND via IS NOT NULL").bind(id).first();
    expect(ev.via).toBe("Claude Code");
    expect(ev.text).not.toContain("via");
  });
  it("refuses what the website refuses that person", async () => {
    const [, d] = await signedIn("dev", { github: "dev1" });
    const id = await request({ status: "new" });
    const r = await act(env, ctx, d, "Claude Code", (req, e, c) => maint.accept(req, e, c, id), `/board/inbox/${id}/accept`, {});
    expect(r.ok).toBe(false);
    expect((await env.DB.prepare("SELECT status FROM requests WHERE id = ?").bind(id).first()).status).toBe("new");
  });
  it("a blocked person's comment is refused", async () => {
    const [, b] = await signedIn("spam");
    await env.DB.prepare("UPDATE people SET blocked = 1 WHERE id = ?").bind(b).run();
    const id = await request({ status: "accepted" });
    const r = await act(env, ctx, b, "Claude Code", (req, e, c) => postComment(req, e, id, c), `/board/${id}/comment`, { body: "Hello" });
    expect(r.ok).toBe(false);
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM comments").first()).n).toBe(0);
  });
  it("a website request can never act as someone else", async () => {
    const victim = await person("victim");
    const id = await request({ status: "accepted" });
    const r = await call(`/board/${id}/claim`, { method: "POST", headers: { "x-act-as": String(victim) } });
    expect(r.headers.get("location") || "").toContain("/board/signin");
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM claim_people").first()).n).toBe(0);
  });
});
