// Small fixes deferred from earlier reviews.
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, person, signedIn, request } from "./helpers.js";
import { mergePeople } from "../src/auth/oauth.js";
import { queueShout, deliverShouts } from "../src/discord.js";

beforeEach(wipe);
afterEach(() => vi.restoreAllMocks());
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();

describe("merging two accounts of one person", () => {
  it("keeps their Works marks and Helpful votes", async () => {
    const keep = await person("keep"), drop = await person("drop"), other = await person("other");
    const id = await request({ status: "ready" });
    await env.DB.prepare("INSERT INTO works (request_id, person_id) VALUES (?, ?)").bind(id, drop).run();
    const cid = (await env.DB.prepare("INSERT INTO comments (request_id, person_id, body, created_at) VALUES (?, ?, 'x', 1) RETURNING id").bind(id, other).first()).id;
    await env.DB.prepare("INSERT INTO comment_votes (comment_id, person_id) VALUES (?, ?)").bind(cid, drop).run();
    await mergePeople(env.DB, keep, drop);
    expect(await one("SELECT person_id FROM works")).toEqual({ person_id: keep });
    expect(await one("SELECT person_id FROM comment_votes")).toEqual({ person_id: keep });
  });
});

describe("one GitHub sign-in a person", () => {
  const ENV = { GITHUB_CLIENT_ID: "gc", GITHUB_CLIENT_SECRET: "gs", GITHUB_TOKEN: "t" };
  let gh;
  beforeEach(() => { vi.spyOn(globalThis, "fetch").mockImplementation(async url => {
    const u = String(url);
    if (u === "https://github.com/login/oauth/access_token") return Response.json({ access_token: "g" });
    if (u === "https://api.github.com/user") return Response.json(gh);
    if (u === "https://api.github.com/user/emails") return Response.json([]);
    if (u.includes("/collaborators/")) return Response.json({ permission: "read" });
    throw new Error("unexpected " + u);
  }); });
  it("adding a second, different GitHub account to a person is refused", async () => {
    const [c, p] = await signedIn("kai");
    await env.DB.prepare("INSERT INTO identities (provider, provider_id, person_id, login) VALUES ('github', '42', ?, 'kai')").bind(p).run();
    gh = { id: 43, login: "kai-alt", name: "Kai" };
    const start = await call("/board/signin/github?link=1&return=%2Fboard%2Fme", { cookie: c, envOver: ENV });
    const state = new URL(start.headers.get("location")).searchParams.get("state");
    const o = start.headers.get("set-cookie").match(/zb_o=[^;]+/)[0];
    const r = await call(`/board/signin/github/callback?code=c&state=${state}`, { cookie: `${c}; ${o}`, envOver: ENV });
    expect(r.status).toBe(400);
    expect((await one("SELECT COUNT(*) AS n FROM identities WHERE provider = 'github'")).n).toBe(1);
  });
});

describe("the similar-items search", () => {
  it("answers 20 times a minute from one address, then waits", async () => {
    let last;
    for (let i = 0; i < 21; i++) last = await call("/board/api/similar?q=screen+black", { headers: { "cf-connecting-ip": "198.51.100.7" } });
    expect(last.status).toBe(429);
  });
});

describe("Discord calls", () => {
  it("give up after a time limit, and the shout waits for the next try", async () => {
    vi.spyOn(globalThis, "fetch").mockImplementation((url, init = {}) => new Promise((_, reject) => { if (init.signal) init.signal.addEventListener("abort", () => reject(new Error("aborted"))); }));
    const p = await person("joshua");
    const E = { ...env, DISCORD_GUILD_ID: "G", DISCORD_GENERAL_ID: "GEN", DISCORD_TOKEN: "b", DISCORD_TIMEOUT_MS: "100" };
    await queueShout(E, null, p, "rank", "Tracker", "is a **Tracker** now!");
    const t = Date.now();
    await deliverShouts(E);
    expect(Date.now() - t).toBeLessThan(3000);
    expect((await one("SELECT sent_at FROM shouts")).sent_at).toBe(null);
  });
});

describe("a request from elsewhere", () => {
  it("gets a page that says so", async () => {
    const r = await call("/board/1/vote", { method: "POST", headers: { Origin: "https://evil.example" } });
    expect(r.status).toBe(403);
    expect(await r.text()).toContain("<h1>");
  });
});
