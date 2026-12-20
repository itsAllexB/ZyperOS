// Bones: only confirmed deeds earn; young accounts and test reports wait;
// nothing pays twice; a block takes everything back.
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, person, request, signedIn } from "./helpers.js";
import { award, release, confirmHeld, totals, rankOf, RANKS, facts, takeBack, closeSeason, giveToy } from "../src/bones.js";
import { refreshSeasoned } from "../src/trust.js";

const ctx = { waitUntil() {} };
const rows = (pid) => env.DB.prepare("SELECT kind, ref, amount, status, season FROM bones WHERE person_id = ? ORDER BY id").bind(pid).all().then(r => r.results);
const toys = (pid) => env.DB.prepare("SELECT toy FROM toys WHERE person_id = ? ORDER BY toy").bind(pid).all().then(r => r.results.map(x => x.toy));
let m;
beforeEach(async () => { await wipe(); [m] = await signedIn("tarik", { github: "tarikbc", maint: true }); });

describe("award", () => {
  it("pays once for the same deed", async () => {
    const p = await person("joshua");
    await award(env, p, "bug_ok", "req:1", 10);
    await award(env, p, "bug_ok", "req:1", 10);
    expect(await rows(p)).toEqual([{ kind: "bug_ok", ref: "req:1", amount: 10, status: "ok", season: null }]);
  });
  it("holds a young account's bones, then counts them when it is seasoned", async () => {
    const y = await person("young", { young: true, discordCreatedAt: Date.now() - 86400000 });
    await refreshSeasoned(env.DB, y);
    await award(env, y, "bug_ok", "req:1", 10);
    expect((await rows(y))[0].status).toBe("held");
    expect((await totals(env.DB, y)).all).toBe(0);
    await env.DB.prepare("UPDATE people SET seasoned_at = 0 WHERE id = ?").bind(y).run();
    await confirmHeld(env, ctx);
    expect((await totals(env.DB, y)).all).toBe(10);
  });
  it("holds what waits for proof until it is released", async () => {
    const p = await person("joshua");
    await award(env, p, "answer", "report:3:1", 2, { held: true });
    await confirmHeld(env, ctx);
    expect((await totals(env.DB, p)).all).toBe(0);
    await release(env, ctx, "answer", "report:3:%");
    expect((await totals(env.DB, p)).all).toBe(2);
  });
  it("caps each kind of deed a day", async () => {
    const p = await person("joshua");
    for (let i = 0; i < 100; i++) await award(env, p, "answer", `report:1:${i}`, 2);
    expect((await totals(env.DB, p)).all).toBe(120);
  });
  it("pays nobody blocked, and a block takes everything back", async () => {
    const p = await person("spam");
    await award(env, p, "bug_ok", "req:1", 10);
    const r = await request({ person_id: p });
    await call(`/board/inbox/${r}/block`, { method: "POST", cookie: m });
    expect((await rows(p)).map(x => x.status)).toEqual(["revoked"]);
    await award(env, p, "bug_ok", "req:2", 10);
    expect((await rows(p)).length).toBe(1);
  });
  it("a maintainer takes one back with a reason the person sees", async () => {
    const p = await person("joshua");
    await award(env, p, "bug_ok", "req:1", 10);
    const id = (await env.DB.prepare("SELECT id FROM bones").first()).id;
    await takeBack(env, id, "It was a duplicate");
    expect(await env.DB.prepare("SELECT status, reason FROM bones").first()).toEqual({ status: "revoked", reason: "It was a duplicate" });
  });
});

describe("deeds the Board confirms", () => {
  it("Accept pays the reporter, and a first bug gives the Tennis Ball", async () => {
    const [, p] = await signedIn("joshua");
    const r = await request({ person_id: p, kind: "bug" });
    await call(`/board/inbox/${r}/accept`, { method: "POST", cookie: m });
    expect(await rows(p)).toEqual([{ kind: "bug_ok", ref: `req:${r}`, amount: 10, status: "ok", season: null }]);
    expect(await toys(p)).toEqual(["ball"]);
  });
  it("an idea accepted pays 10, and no ball", async () => {
    const p = await person("joshua");
    const r = await request({ person_id: p, kind: "idea" });
    await call(`/board/inbox/${r}/accept`, { method: "POST", cookie: m });
    expect((await rows(p))[0].kind).toBe("idea_ok");
    expect(await toys(p)).toEqual([]);
  });
  it("a report merged into another pays its reporter 5", async () => {
    const a = await person("first"), b = await person("second");
    const t = await request({ person_id: a, status: "accepted" });
    const r = await request({ person_id: b });
    await call(`/board/inbox/${r}/merge/${t}`, { method: "POST", cookie: m });
    expect(await rows(b)).toEqual([{ kind: "merged_second", ref: `req:${r}`, amount: 5, status: "ok", season: null }]);
  });
});

describe("ranks", () => {
  it("bones alone reach Barker; Fetcher needs a confirmed deed too", () => {
    expect(RANKS.map(r => r.name)).toEqual(["Pup", "Barker", "Fetcher", "Tracker", "Guard Dog", "Pack Leader"]);
    expect(rankOf(60, { deeds: 0, kinds: 0, fixed: false, logs: false, seasons: 0 })).toBe(1);
    expect(rankOf(300, { deeds: 0, kinds: 0, fixed: false, logs: false, seasons: 0 })).toBe(1);
    expect(rankOf(300, { deeds: 1, kinds: 1, fixed: false, logs: false, seasons: 1 })).toBe(2);
  });
  it("Tracker needs a fix shipped or a report with logs; Guard Dog two kinds; Pack Leader three kinds and two seasons", () => {
    const f = { deeds: 9, kinds: 1, fixed: false, logs: false, seasons: 1 };
    expect(rankOf(700, f)).toBe(2);
    expect(rankOf(700, { ...f, logs: true })).toBe(3);
    expect(rankOf(2000, { ...f, logs: true })).toBe(3);
    expect(rankOf(2000, { ...f, logs: true, kinds: 2 })).toBe(4);
    expect(rankOf(5000, { ...f, logs: true, kinds: 3, seasons: 1 })).toBe(4);
    expect(rankOf(5000, { ...f, logs: true, kinds: 3, seasons: 2 })).toBe(5);
  });
  it("facts come from the ledger", async () => {
    const p = await person("joshua");
    await award(env, p, "bug_ok", "req:1", 10);
    await award(env, p, "bug_fixed", "req:1", 20);
    await award(env, p, "pr_merged", "pr:5", 30);
    expect(await facts(env.DB, p)).toMatchObject({ deeds: 3, kinds: 2, fixed: true, seasons: 1 });
  });
});

describe("seasons", () => {
  it("a final release closes the season: its bones carry its version, the top 3 get the Gold Ball", async () => {
    const ps = [];
    for (const [n, b] of [["a", 50], ["b", 40], ["c", 30], ["d", 20]]) { const p = await person(n); ps.push(p); await award(env, p, "bug_ok", `req:${n}`, b); }
    const held = await person("h", { young: true, discordCreatedAt: Date.now() - 86400000 });
    await refreshSeasoned(env.DB, held);
    await award(env, held, "bug_ok", "req:h", 99);
    const thanks = await closeSeason(env, ctx, "1.1.2");
    expect((await rows(ps[0]))[0].season).toBe("1.1.2");
    expect((await rows(held))[0].season).toBe(null);
    expect(await toys(ps[0])).toEqual(["gold"]);
    expect(await toys(ps[3])).toEqual([]);
    expect(thanks.map(t => t.name)).toEqual(["a", "b", "c", "d"]);
    expect((await totals(env.DB, ps[0])).season).toBe(0);
  });
  it("a toy is given once", async () => {
    const p = await person("joshua");
    expect(await giveToy(env, ctx, p, "rope")).toBe(true);
    expect(await giveToy(env, ctx, p, "rope")).toBe(false);
  });
});
