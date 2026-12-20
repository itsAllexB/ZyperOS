import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, sessionOf, person, request, vote } from "./helpers.js";
import { discordCreatedAt } from "../src/auth/oauth.js";

let users, permission;
beforeEach(async () => {
  await wipe();
  users = { discord: { id: "175928847299117063", username: "sami_d", global_name: "Sami" }, github: { id: 42, login: "kai-dev", name: "Kai" } };
  permission = "read";
  vi.spyOn(globalThis, "fetch").mockImplementation(async (url, init) => {
    const u = String(url);
    if (u === "https://discord.com/api/oauth2/token") return Response.json({ access_token: "d" });
    if (u === "https://discord.com/api/users/@me") return Response.json(users.discord);
    if (u === "https://github.com/login/oauth/access_token") return Response.json({ access_token: "g" });
    if (u === "https://api.github.com/user") return Response.json(users.github);
    if (u === "https://api.github.com/user/emails") return Response.json([{ email: users.github.email || "kai@example.com", primary: true, verified: true }]);
    if (u.startsWith("https://api.github.com/repos/tarikbc/ZyperOS/collaborators/")) return Response.json({ permission });
    throw new Error("unexpected fetch " + u);
  });
});
afterEach(() => vi.restoreAllMocks());

const ENV = { DISCORD_CLIENT_ID: "dc", DISCORD_CLIENT_SECRET: "ds", GITHUB_CLIENT_ID: "gc", GITHUB_CLIENT_SECRET: "gs", GITHUB_TOKEN: "t" };
async function signIn(provider, { ret = "/board/new", cookie, link } = {}) {
  const start = await call(`/board/signin/${provider}?return=${encodeURIComponent(ret)}${link ? "&link=1" : ""}`, { cookie, envOver: ENV });
  expect(start.status).toBe(303);
  const state = new URL(start.headers.get("location")).searchParams.get("state");
  const o = start.headers.get("set-cookie").match(/zb_o=[^;]+/)[0];
  return call(`/board/signin/${provider}/callback?code=c&state=${state}`, { cookie: [o, cookie].filter(Boolean).join("; "), envOver: ENV });
}
const me = async cookie => (await call("/board/me", { cookie })).text();

describe("Discord", () => {
  it("a first sign-in gets the vote and follow waiting from the old thread", async () => {
    const rid = await request({ status: "accepted" });
    await env.DB.prepare("INSERT INTO pending_interest (request_id, provider, provider_id, vote) VALUES (?, 'discord', ?, 1)").bind(rid, users.discord.id).run();
    await signIn("discord");
    const pid = (await env.DB.prepare("SELECT person_id FROM identities WHERE provider = 'discord'").first()).person_id;
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM votes WHERE request_id = ? AND person_id = ?").bind(rid, pid).first()).n).toBe(1);
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM pending_interest").first()).n).toBe(0);
  });
  it("makes a person with the Discord name and account age", async () => {
    const r = await signIn("discord");
    expect(r.headers.get("location")).toBe("/board/new");
    const p = await env.DB.prepare("SELECT name, discord_created_at FROM people").first();
    expect(p).toEqual({ name: "Sami", discord_created_at: discordCreatedAt("175928847299117063") });
    expect(discordCreatedAt("175928847299117063")).toBe(1462015105796);
  });
  it("finds the same person the next time", async () => {
    await signIn("discord"); await signIn("discord");
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM people").first()).n).toBe(1);
  });
  it("refuses a wrong state", async () => {
    const r = await call("/board/signin/discord/callback?code=c&state=x", { cookie: "zb_o=y", envOver: ENV });
    expect(r.status).toBe(400);
  });
});

describe("GitHub", () => {
  it("is a developer", async () => {
    const s = sessionOf(await signIn("github"));
    expect(await me(s)).toContain("Developer");
  });
  it("is a maintainer with write access", async () => {
    permission = "write";
    const s = sessionOf(await signIn("github"));
    expect(await me(s)).toContain("Maintainer");
  });
});

describe("one person, two sign-ins", () => {
  it("adds a second method to the signed-in person", async () => {
    const s = sessionOf(await signIn("discord"));
    await signIn("github", { cookie: s, link: true });
    const n = await env.DB.prepare("SELECT COUNT(*) AS n FROM identities i JOIN people p ON p.id = i.person_id WHERE p.deleted_at IS NULL").first();
    expect(n.n).toBe(2);
    expect((await env.DB.prepare("SELECT COUNT(DISTINCT person_id) AS n FROM identities").first()).n).toBe(1);
  });
  it("merges two people: one vote each, everything carried over", async () => {
    const sd = sessionOf(await signIn("discord"));
    const sg = sessionOf(await signIn("github"));
    const pd = (await env.DB.prepare("SELECT person_id FROM identities WHERE provider='discord'").first()).person_id;
    const pg = (await env.DB.prepare("SELECT person_id FROM identities WHERE provider='github'").first()).person_id;
    const both = await request({ status: "accepted" }), mine = await request({ person_id: pg });
    await vote(both, pd); await vote(both, pg);
    await signIn("github", { cookie: sd, link: true });
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM votes WHERE request_id = ?").bind(both).first()).n).toBe(1);
    expect((await env.DB.prepare("SELECT person_id FROM requests WHERE id = ?").bind(mine).first()).person_id).toBe(pd);
    expect((await env.DB.prepare("SELECT deleted_at FROM people WHERE id = ?").bind(pg).first()).deleted_at).toBeTruthy();
    expect(await me(sg)).not.toContain("Developer");
  });
});

describe("imported requests", () => {
  it("become the person's on first sign-in, with a follow", async () => {
    const id = await request({ status: "accepted", origin_provider: "discord", origin_id: "175928847299117063", origin_name: "sami_d" });
    await signIn("discord");
    const pid = (await env.DB.prepare("SELECT person_id FROM identities").first()).person_id;
    expect((await env.DB.prepare("SELECT person_id FROM requests WHERE id = ?").bind(id).first()).person_id).toBe(pid);
    expect(await env.DB.prepare("SELECT 1 AS x FROM follows WHERE request_id = ? AND person_id = ?").bind(id, pid).first()).toEqual({ x: 1 });
  });
  it("by the GitHub account id, never by a login someone else can take", async () => {
    const byId = await request({ status: "accepted", origin_provider: "github", origin_id: "42" });
    const byLogin = await request({ status: "accepted", origin_provider: "github", origin_id: "kai-dev" });
    await signIn("github");
    expect((await env.DB.prepare("SELECT person_id FROM requests WHERE id = ?").bind(byId).first()).person_id).toBeTruthy();
    expect((await env.DB.prepare("SELECT person_id FROM requests WHERE id = ?").bind(byLogin).first()).person_id).toBeNull();
  });
});

describe("roles stay true", () => {
  it("a maintainer's old login, taken by someone new, makes nobody a maintainer", async () => {
    permission = "write";
    await signIn("github");
    users.github = { id: 99, login: "kai-dev", name: "Someone else", email: "else@example.com" };
    permission = "read";
    const s = sessionOf(await signIn("github"));
    expect(await me(s)).not.toContain("Maintainer");
  });
  it("write access taken away ends the maintainer role within a day", async () => {
    permission = "write";
    const s = sessionOf(await signIn("github"));
    permission = "read";
    await env.DB.prepare("UPDATE role_cache SET checked_at = ?").bind(Date.now() - 2 * 86400000).run();
    expect(await me(s)).not.toContain("Maintainer");
  });
});

describe("blocks", () => {
  it("merging with a blocked person keeps the block", async () => {
    const sd = sessionOf(await signIn("discord"));
    await signIn("github");
    await env.DB.prepare("UPDATE people SET blocked = 1 WHERE id = (SELECT person_id FROM identities WHERE provider = 'github')").run();
    await signIn("github", { cookie: sd, link: true });
    const p = await env.DB.prepare("SELECT blocked FROM people WHERE id = (SELECT person_id FROM identities WHERE provider = 'discord')").first();
    expect(p.blocked).toBe(1);
  });
});
