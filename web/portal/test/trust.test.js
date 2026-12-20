// Who counts: votes and bones of young accounts wait; blocked never count.
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, person, request, vote, signedIn } from "./helpers.js";
import { seasonedAt, refreshSeasoned, refreshJoined } from "../src/trust.js";

const DAY = 86400000;
beforeEach(wipe);
afterEach(() => vi.restoreAllMocks());
const at = id => env.DB.prepare("SELECT seasoned_at FROM people WHERE id = ?").bind(id).first().then(r => r.seasoned_at);

describe("when a person counts", () => {
  const t = Date.now();
  it("a Discord or GitHub account 90 days old counts at once", () => {
    expect(seasonedAt({ created_at: t, discord_created_at: t - 100 * DAY })).toBe(t - 10 * DAY);
    expect(seasonedAt({ created_at: t, github_created_at: t - 91 * DAY })).toBe(t - DAY);
  });
  it("a young Discord account counts after 7 days on our Discord", () => {
    expect(seasonedAt({ created_at: t, discord_created_at: t - 10 * DAY, discord_joined_at: t - 3 * DAY })).toBe(t + 4 * DAY);
  });
  it("an email-only account counts after 30 days on the Board", () => {
    expect(seasonedAt({ created_at: t - 31 * DAY })).toBe(t - DAY);
    expect(seasonedAt({ created_at: t - 31 * DAY, discord_created_at: t - 5 * DAY })).toBe(t + 85 * DAY);
  });
  it("refreshSeasoned keeps it on the person, and a maintainer counts at once", async () => {
    const young = await person("new", { young: true, discordCreatedAt: Date.now() - 5 * DAY });
    await refreshSeasoned(env.DB, young);
    expect(await at(young)).toBeGreaterThan(Date.now());
    const [, m] = await signedIn("tarik", { github: "tarikbc", maint: true, young: true });
    await refreshSeasoned(env.DB, m);
    expect(await at(m)).toBe(0);
  });
});

describe("votes", () => {
  it("a young account's vote does not count in the totals or the order", async () => {
    const a = await request({ status: "accepted", title: "Has one real vote" });
    const b = await request({ status: "accepted", title: "Has two young votes" });
    await vote(a, await person("old"));
    for (const n of ["y1", "y2"]) { const y = await person(n, { young: true, discordCreatedAt: Date.now() - DAY }); await refreshSeasoned(env.DB, y); await vote(b, y); }
    const html = await (await call("/board")).text();
    expect(html.indexOf("Has one real vote")).toBeLessThan(html.indexOf("Has two young votes"));
    expect((await (await call(`/board/${b}`)).text())).toMatch(/aria-label="Vote"[^>]*>[^]*?<span>0<\/span>/);
  });
  it("its own vote still shows as given, with when it counts", async () => {
    const r = await request({ status: "accepted" });
    const [c, y] = await signedIn("young", { young: true, discordCreatedAt: Date.now() - DAY });
    await refreshSeasoned(env.DB, y);
    await vote(r, y);
    expect(await (await call(`/board/${r}`, { cookie: c })).text()).toContain('aria-pressed="true"');
    expect(await (await call("/board/me", { cookie: c })).text()).toMatch(/Your votes and bones count from \d+ \w+/);
  });
});

describe("account ages from sign-in", () => {
  const ENV = { DISCORD_CLIENT_ID: "dc", DISCORD_CLIENT_SECRET: "ds", GITHUB_CLIENT_ID: "gc", GITHUB_CLIENT_SECRET: "gs", GITHUB_TOKEN: "t", DISCORD_GUILD_ID: "G", DISCORD_TOKEN: "b" };
  async function signIn(provider) {
    const start = await call(`/board/signin/${provider}?return=%2Fboard`, { envOver: ENV });
    const state = new URL(start.headers.get("location")).searchParams.get("state");
    const o = start.headers.get("set-cookie").match(/zb_o=[^;]+/)[0];
    return call(`/board/signin/${provider}/callback?code=c&state=${state}`, { cookie: o, envOver: ENV });
  }
  it("GitHub's account date is kept", async () => {
    vi.spyOn(globalThis, "fetch").mockImplementation(async url => {
      const u = String(url);
      if (u === "https://github.com/login/oauth/access_token") return Response.json({ access_token: "g" });
      if (u === "https://api.github.com/user") return Response.json({ id: 42, login: "kai", name: "Kai", created_at: "2020-01-02T00:00:00Z" });
      if (u === "https://api.github.com/user/emails") return Response.json([]);
      if (u.includes("/collaborators/")) return Response.json({ permission: "read" });
      throw new Error("unexpected " + u);
    });
    await signIn("github");
    const p = await env.DB.prepare("SELECT github_created_at, seasoned_at FROM people").first();
    expect(p.github_created_at).toBe(Date.parse("2020-01-02T00:00:00Z"));
    expect(p.seasoned_at).toBe(Date.parse("2020-01-02T00:00:00Z") + 90 * DAY);
  });
  it("Discord's join date on our server is asked of Zyper", async () => {
    const joined = new Date(Date.now() - 2 * DAY).toISOString();
    vi.spyOn(globalThis, "fetch").mockImplementation(async url => {
      const u = String(url);
      if (u === "https://discord.com/api/oauth2/token") return Response.json({ access_token: "d" });
      if (u === "https://discord.com/api/users/@me") return Response.json({ id: "1430000000000000000", username: "n", global_name: "N" });
      if (u === "https://discord.com/api/v10/guilds/G/members/1430000000000000000") return Response.json({ joined_at: joined });
      throw new Error("unexpected " + u);
    });
    await signIn("discord");
    const p = await env.DB.prepare("SELECT discord_joined_at, seasoned_at FROM people").first();
    expect(p.discord_joined_at).toBe(Date.parse(joined));
    expect(p.seasoned_at).toBeLessThanOrEqual(Date.parse(joined) + 7 * DAY);
  });
  it("the daily job asks again for young Discord people who had not joined", async () => {
    const y = await person("y", { young: true, discordCreatedAt: Date.now() - DAY });
    await env.DB.prepare("INSERT INTO identities (provider, provider_id, person_id) VALUES ('discord', '99', ?)").bind(y).run();
    await refreshSeasoned(env.DB, y);
    const joined = new Date(Date.now() - 8 * DAY).toISOString();
    vi.spyOn(globalThis, "fetch").mockImplementation(async url => String(url).endsWith("/guilds/G/members/99") ? Response.json({ joined_at: joined }) : new Response("", { status: 404 }));
    await refreshJoined({ ...env, DISCORD_GUILD_ID: "G", DISCORD_TOKEN: "b" });
    expect(await at(y)).toBeLessThanOrEqual(Date.now());
  });
});

describe("a deleted person", () => {
  it("no longer counts, even if a vote row is left", async () => {
    const r = await request({ status: "accepted" });
    const p = await person("gone");
    await vote(r, p);
    await env.DB.prepare("UPDATE people SET deleted_at = 1 WHERE id = ?").bind(p).run();
    expect(await (await call(`/board/${r}`)).text()).toMatch(/aria-label="Vote"[^>]*>[^]*?<span>0<\/span>/);
  });
});
