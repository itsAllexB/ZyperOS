import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import dbSource from "../src/db.js?raw";
import * as db from "../src/db.js";
import { wipe, person, request, vote } from "./helpers.js";

beforeEach(wipe);
const titles = rows => rows.map(r => r.title);

describe("people and identities", () => {
  it("finds a person by a sign-in identity", async () => {
    const p = await person("kai", { email: "k@example.com" });
    await db.addIdentity(env.DB, "github", "123", p, "kai-dev");
    expect(await db.identity(env.DB, "github", "123")).toMatchObject({ person_id: p, login: "kai-dev" });
    expect(await db.identity(env.DB, "discord", "123")).toBeNull();
    expect(await db.personById(env.DB, p)).toMatchObject({ name: "kai", email: "k@example.com" });
  });
});

describe("listRequests", () => {
  let a, b;
  beforeEach(async () => {
    a = await person("a"); b = await person("b");
    const mk = async (title, status, votes) => { const id = await request({ title, status }); for (const p of votes) await vote(id, p); return id; };
    await mk("accepted 1", "accepted", [a]);
    await mk("progress 2", "progress", [a, b]);
    await mk("ready 0", "ready", []);
    await mk("released", "released", [a]);
    await mk("new one", "new", [a]);
    await mk("closed", "closed", []);
    await mk("hidden", "hidden", []);
    await mk("draft", "draft", []);
    await mk("merged", "merged", []);
  });
  it("top: accepted, in progress and ready, by votes", async () => {
    expect(titles(await db.listRequests(env.DB, { filter: "top" }))).toEqual(["progress 2", "accepted 1", "ready 0"]);
  });
  it("newest: the open ones, newest first (released ones have their own tab)", async () => {
    expect(titles(await db.listRequests(env.DB, { sort: "newest" }))).toEqual(["ready 0", "progress 2", "accepted 1"]);
  });
  it("new, ready and released hold only their own", async () => {
    expect(titles(await db.listRequests(env.DB, { tab: "new" }))).toEqual(["new one"]);
    expect(titles(await db.listRequests(env.DB, { tab: "ready" }))).toEqual(["ready 0"]);
    expect(titles(await db.listRequests(env.DB, { tab: "released" }))).toEqual(["released"]);
  });
  it("carries the vote count and the viewer's own vote", async () => {
    const rows = await db.listRequests(env.DB, { viewerId: b });
    expect(rows.map(r => [r.votes, r.voted])).toEqual([[2, 1], [1, 0], [0, 0]]);
  });
});

describe("setStatus", () => {
  it("writes the status, the extra fields and one history line", async () => {
    const id = await request();
    await db.setStatus(env.DB, id, "ready", "Ready to test in 1.1.2-rc.4", { ready_in: "1.1.2-rc.4" });
    expect(await db.requestById(env.DB, id)).toMatchObject({ status: "ready", ready_in: "1.1.2-rc.4" });
    const ev = await env.DB.prepare("SELECT text FROM events WHERE request_id = ?").bind(id).all();
    expect(ev.results.map(e => e.text)).toEqual(["Ready to test in 1.1.2-rc.4"]);
  });
  it("refuses a field that is not a request's", async () => {
    const id = await request();
    await expect(db.setStatus(env.DB, id, "accepted", "x", { "status; DROP": 1 })).rejects.toThrow();
  });
});

describe("countSince", () => {
  it("counts a person's requests since a time", async () => {
    const p = await person();
    await request({ person_id: p }); await request({ person_id: p });
    expect(await db.countSince(env.DB, "requests", p, Date.now() - 60000)).toBe(2);
    expect(await db.countSince(env.DB, "requests", p, Date.now() + 60000)).toBe(0);
  });
});

it("never deletes a request", () => {
  expect(dbSource).not.toMatch(/DELETE\s+FROM\s+requests/i);
});
