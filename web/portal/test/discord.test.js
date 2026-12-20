// Zyper on Discord: two roles at most from the Board, shout-outs for big
// moments, the release's thank-you, and the welcome post.
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, person } from "./helpers.js";
import { makeRoles, syncRole, deliverShouts, queueShout, seasonRoles } from "../src/discord.js";
import { award, endSeason } from "../src/bones.js";

const E = () => ({ ...env, DISCORD_GUILD_ID: "G", DISCORD_GENERAL_ID: "GEN", DISCORD_TOKEN: "b", ORIGIN: "https://zyperos.com" });
let calls, memberRoles, made;
beforeEach(async () => {
  await wipe();
  calls = []; memberRoles = {}; made = [];
  vi.spyOn(globalThis, "fetch").mockImplementation(async (url, init = {}) => {
    const u = String(url).replace("https://discord.com/api/v10", ""), method = init.method || "GET";
    const body = init.body ? JSON.parse(init.body) : null;
    calls.push({ method, u, body });
    if (u === "/guilds/G/roles" && method === "GET") return Response.json(made.map((name, i) => ({ id: "R" + i, name })));
    if (u === "/guilds/G/roles" && method === "POST") { made.push(body.name); return Response.json({ id: "R" + (made.length - 1), name: body.name }); }
    let m = u.match(/^\/guilds\/G\/members\/(\w+)$/);
    if (m) return Response.json({ roles: memberRoles[m[1]] || [] });
    m = u.match(/^\/guilds\/G\/members\/(\w+)\/roles\/(\w+)$/);
    if (m) { const r = memberRoles[m[1]] = memberRoles[m[1]] || []; if (method === "PUT") r.push(m[2]); else memberRoles[m[1]] = r.filter(x => x !== m[2]); return new Response(null, { status: 204 }); }
    return Response.json({ id: "msg1" });
  });
});
afterEach(() => vi.restoreAllMocks());
const withDiscord = async (name, did) => { const p = await person(name); await env.DB.prepare("INSERT INTO identities (provider, provider_id, person_id) VALUES ('discord', ?, ?)").bind(did, p).run(); return p; };
const posts = () => calls.filter(c => c.method === "POST" && c.u === "/channels/GEN/messages").map(c => c.body);

describe("roles", () => {
  it("makes the four rank roles and the season role once", async () => {
    await makeRoles(E());
    await makeRoles(E());
    expect(made).toEqual(["Fetcher", "Tracker", "Guard Dog", "Pack Leader", "Top of the season"]);
  });
  it("gives the rank role, and swaps it at the next rank: one at a time", async () => {
    await makeRoles(E());
    const p = await withDiscord("joshua", "D1");
    await env.DB.prepare("UPDATE people SET rank_role = 'Fetcher' WHERE id = ?").bind(p).run();
    await syncRole(E(), null, p);
    expect(memberRoles.D1).toEqual(["R0"]);
    await env.DB.prepare("UPDATE people SET rank_role = 'Tracker' WHERE id = ?").bind(p).run();
    await syncRole(E(), null, p);
    expect(memberRoles.D1).toEqual(["R1"]);
  });
  it("Pup and Barker get no role, and a block takes every Board role away", async () => {
    await makeRoles(E());
    const p = await withDiscord("joshua", "D1");
    memberRoles.D1 = ["R2", "R4", "TESTER"];
    await env.DB.prepare("UPDATE people SET rank_role = 'Barker', blocked = 1 WHERE id = ?").bind(p).run();
    await syncRole(E(), null, p);
    expect(memberRoles.D1).toEqual(["TESTER"]);
  });
  it("a rank-up through bones gives the role", async () => {
    await makeRoles(E());
    const p = await withDiscord("joshua", "D1");
    await award(E(), p, "bug_ok", "req:1", 10);
    await award(E(), p, "bug_fixed", "req:1", 200);
    expect(memberRoles.D1).toEqual(["R0"]);
  });
});

describe("shout-outs", () => {
  it("go to #general with an @mention of that person only", async () => {
    const p = await withDiscord("joshua", "D1");
    await queueShout(E(), null, p, "rank", "Tracker", "is a **Tracker** now!");
    await deliverShouts(E());
    expect(posts()).toEqual([{ content: "<@D1> is a **Tracker** now!", allowed_mentions: { users: ["D1"] }, flags: 4 }]);
    await deliverShouts(E());
    expect(posts().length).toBe(1);
  });
  it("one a day for one person; the next waits", async () => {
    const p = await withDiscord("joshua", "D1");
    await queueShout(E(), null, p, "rank", "Tracker", "is a **Tracker** now!");
    await queueShout(E(), null, p, "toy", "duck", "found a secret toy!");
    await deliverShouts(E());
    expect(posts().length).toBe(1);
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM shouts WHERE sent_at IS NULL").first()).n).toBe(1);
  });
  it("never for someone who turned them off or is blocked", async () => {
    const a = await withDiscord("quiet", "D2"), b = await withDiscord("spam", "D3");
    await env.DB.prepare("UPDATE people SET shoutouts = 0 WHERE id = ?").bind(a).run();
    await env.DB.prepare("UPDATE people SET blocked = 1 WHERE id = ?").bind(b).run();
    await queueShout(E(), null, a, "rank", "Tracker", "is a **Tracker** now!");
    await queueShout(E(), null, b, "rank", "Tracker", "is a **Tracker** now!");
    await deliverShouts(E());
    expect(posts()).toEqual([]);
  });
  it("someone with no Discord is named in bold, with no ping", async () => {
    const p = await person("kai");
    await queueShout(E(), null, p, "shipped", "req:1", "'s idea **Rewind** shipped in 1.1.3!");
    await deliverShouts(E());
    expect(posts()).toEqual([{ content: "**kai**'s idea **Rewind** shipped in 1.1.3!", allowed_mentions: { users: [] }, flags: 4 }]);
  });
  it("a name that tries to ping everyone pings nobody", async () => {
    const p = await person("@everyone");
    await queueShout(E(), null, p, "rank", "Tracker", "is a **Tracker** now!");
    await deliverShouts(E());
    expect(posts()[0].allowed_mentions).toEqual({ users: [] });
    expect(posts()[0].content).not.toContain("@everyone");
  });
});

describe("the release", () => {
  it("thanks everyone with bones this season, and moves the season role to the top 3", async () => {
    await makeRoles(E());
    const ids = [];
    for (const [n, d, b] of [["a", "DA", 50], ["b", "DB", 40], ["c", "DC", 30], ["d", "DD", 20]]) { const p = await withDiscord(n, d); ids.push(p); await award(E(), p, "bug_fixed", `req:${n}`, b); }
    await endSeason(E(), null, "1.1.3");
    await deliverShouts(E());
    const thanks = posts().find(x => x.content.startsWith("**1.1.3 is out!**"));
    expect(thanks.content).toContain("<@DA>, <@DB>, <@DC> and <@DD>");
    expect(thanks.allowed_mentions.users).toEqual(["DA", "DB", "DC", "DD"]);
    expect(memberRoles.DA).toContain("R4");
    expect(memberRoles.DD || []).not.toContain("R4");
    expect(calls.some(c => c.method === "PATCH" && c.u === "/guilds/G/roles/R4" && c.body.name === "Top of 1.1.3")).toBe(true);
    expect(await seasonRoles(E())).toEqual(["DA", "DB", "DC"]);
  });
});

describe("the maintainers' Discord page", () => {
  it("makes the roles and posts the welcome, for maintainers only", async () => {
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const [c] = await signedIn("other");
    expect((await call("/board/discord", { cookie: c, envOver: E() })).status).toBe(404);
    await call("/board/discord/roles", { method: "POST", cookie: m, envOver: E() });
    expect(made.length).toBe(5);
    await call("/board/discord/welcome", { method: "POST", cookie: m, envOver: E(), form: { channel: "1569502641552236655" } });
    const w = calls.find(x => x.method === "POST" && x.u === "/channels/1569502641552236655/messages");
    expect(w.body.content).toContain("https://zyperos.com/board");
    expect(calls.some(x => x.method === "PUT" && x.u === "/channels/1569502641552236655/pins/msg1")).toBe(true);
  });
});

describe("people's words in Zyper's posts", () => {
  it("an idea's title stays plain: no link, no formatting, no preview", async () => {
    const { onShipped } = await import("../src/bones.js");
    const p = await withDiscord("joshua", "D1");
    const id = (await env.DB.prepare("INSERT INTO requests (kind, title, status, person_id, created_at, updated_at) VALUES ('idea', '**Free** https://evil.example @here', 'released', ?, 1, 1) RETURNING id").bind(p).first()).id;
    await onShipped(E(), null, id, "1.1.3");
    await deliverShouts(E());
    const s = posts()[0];
    expect(s.content).not.toContain("https://evil");
    expect(s.content).not.toContain("@here");
    expect(s.content).toContain("\\*\\*Free\\*\\*");
    expect(s.flags).toBe(4);
  });
});
