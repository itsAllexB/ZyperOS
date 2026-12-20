// /bug and /idea on Discord: the form becomes a New post on the Board, in the
// person's name, under the Board's own rules
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, person } from "./helpers.js";
import { discordPost } from "../src/discordpost.js";

beforeEach(wipe);
afterEach(() => vi.restoreAllMocks());
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
// A Discord id made years ago (its first 42 bits are the time since 2015)
const OLD = String((BigInt(Date.parse("2021-01-01") - 1420070400000) << 22n) + 7n);
const NEW = String((BigInt(Date.now() - 86400000 - 1420070400000) << 22n) + 7n);
const E = () => ({ ...env, ORIGIN: "https://zyperos.com", DISCORD_REVIEW_ID: "" });
const form = (o = {}) => ({ kind: "idea", title: "Stream the screen", body: "Over USB or Wi-Fi", handheld: "", user: { id: OLD, name: "Ben-Igel" }, ...o });

describe("a post from Discord", () => {
  it("waits for review, linked to the Discord account of someone not on the Board yet", async () => {
    const r = await discordPost(E(), form());
    expect(r.url).toBe(`https://zyperos.com/board/${r.id}`);
    const x = await one("SELECT kind, title, status, handheld, person_id, origin_provider, origin_id, origin_name FROM requests WHERE id = ?", r.id);
    expect(x).toEqual({ kind: "idea", title: "Stream the screen", status: "new", handheld: "Every handheld", person_id: null, origin_provider: "discord", origin_id: OLD, origin_name: "Ben-Igel" });
  });
  it("is the person's own, with their vote, when they signed in with that Discord", async () => {
    const p = await person("ben");
    await env.DB.prepare("INSERT INTO identities (provider, provider_id, person_id) VALUES ('discord', ?, ?)").bind(OLD, p).run();
    const r = await discordPost(E(), form({ kind: "bug", handheld: "r36s" }));
    expect(await one("SELECT person_id, handheld, kind FROM requests WHERE id = ?", r.id)).toEqual({ person_id: p, handheld: "R36S", kind: "bug" });
    expect(await one("SELECT COUNT(*) AS n FROM votes WHERE request_id = ? AND person_id = ?", r.id, p)).toEqual({ n: 1 });
  });
  it("keeps a handheld it does not know in the text", async () => {
    const r = await discordPost(E(), form({ handheld: "Miyoo Flip" }));
    const x = await one("SELECT handheld, body FROM requests WHERE id = ?", r.id);
    expect(x.handheld).toBe("Every handheld");
    expect(x.body).toContain("Handheld: Miyoo Flip");
  });
  it("follows the day's limits: one for a new Discord account, five for others", async () => {
    expect((await discordPost(E(), form({ user: { id: NEW, name: "new" } }))).id).toBeTruthy();
    expect((await discordPost(E(), form({ user: { id: NEW, name: "new" }, title: "Two" }))).error).toMatch(/tomorrow/);
    for (let i = 0; i < 5; i++) expect((await discordPost(E(), form({ title: "Idea " + i }))).id).toBeTruthy();
    expect((await discordPost(E(), form({ title: "Six" }))).error).toMatch(/tomorrow/);
  });
  it("refuses a blocked person and an empty title", async () => {
    const p = await person("bad");
    await env.DB.prepare("UPDATE people SET blocked = 1 WHERE id = ?").bind(p).run();
    await env.DB.prepare("INSERT INTO identities (provider, provider_id, person_id) VALUES ('discord', ?, ?)").bind(OLD, p).run();
    expect((await discordPost(E(), form())).error).toBeTruthy();
    expect((await discordPost(E(), form({ title: "  ", user: { id: NEW + "1", name: "x" } }))).error).toBeTruthy();
  });
});
