// #mod-log hears of a post or an outside pull request waiting for review only
// after an hour in which no moderator opened the review page
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, request, signedIn } from "./helpers.js";
import { tellPending } from "../src/discord.js";
import { discordPost } from "../src/discordpost.js";
beforeEach(wipe);
afterEach(() => vi.restoreAllMocks());
const HOUR = 3600000;
const E = () => ({ ...env, DISCORD_TOKEN: "b", DISCORD_REVIEW_ID: "MOD", ORIGIN: "https://zyperos.com", PAGE_CACHE_SECONDS: "" });
let sent;
beforeEach(() => { sent = []; vi.spyOn(globalThis, "fetch").mockImplementation(async (url, init = {}) => { if (String(url).startsWith("https://discord.com/")) sent.push({ u: String(url), body: JSON.parse(init.body || "null") }); return Response.json({ id: "m" }); }); });
const age = (id, ms) => env.DB.prepare("UPDATE requests SET created_at = ? WHERE id = ?").bind(Date.now() - ms, id).run();

describe("the review notice waits an hour", () => {
  it("a new post is not told at once", async () => {
    const OLD = String((BigInt(Date.parse("2021-01-01") - 1420070400000) << 22n) + 7n);
    await discordPost(E(), { kind: "idea", title: "Fresh one", body: "", handheld: "", user: { id: OLD, name: "ben" } });
    expect(sent).toHaveLength(0);
  });
  it("after an hour with nobody on the review page, one message lists what waits, and only once", async () => {
    const a = await request({ status: "new", title: "Waiting one" });
    const b = await request({ status: "new", kind: "bug", title: "Waiting two" });
    await age(a, 2 * HOUR); await age(b, 90 * 60000);
    await tellPending(E());
    expect(sent).toHaveLength(1);
    expect(sent[0].u).toBe("https://discord.com/api/v10/channels/MOD/messages");
    expect(sent[0].body.content).toContain("2 posts wait for review for over an hour");
    expect(sent[0].body.content).toContain("Waiting one");
    expect(sent[0].body.content).toContain("Waiting two");
    expect(sent[0].body.content).toContain("https://zyperos.com/board/inbox");
    expect(sent[0].body.allowed_mentions).toEqual({ parse: [] });
    await tellPending(E());
    expect(sent).toHaveLength(1);
  });
  it("not before the hour, and not once a moderator opened the review page after it came in", async () => {
    const young = await request({ status: "new", title: "Too young" });
    await age(young, 30 * 60000);
    await tellPending(E());
    expect(sent).toHaveLength(0);
    const seen = await request({ status: "new", title: "Seen one" });
    await age(seen, 2 * HOUR);
    const [m] = await signedIn("mod", { github: "modder", maint: true });
    await call("/board/inbox", { cookie: m });
    await tellPending(E());
    expect(sent).toHaveLength(0);
  });
  it("not for a post that left New", async () => {
    const a = await request({ status: "accepted", title: "Done already" });
    await age(a, 2 * HOUR);
    await tellPending(E());
    expect(sent).toHaveLength(0);
  });
  it("an outside pull request without an item waits the same hour; a maintainer's visit stops it", async () => {
    const ins = (n, ms) => env.DB.prepare("INSERT INTO unlinked_prs (number, title, url, author_id, author_login, state, created_at) VALUES (?, ?, ?, '7', 'outsider', 'open', ?)").bind(n, "PR " + n, "https://github.com/x/" + n, Date.now() - ms).run();
    await ins(520, 2 * HOUR); await ins(521, 10 * 60000);
    await tellPending(E());
    expect(sent).toHaveLength(1);
    expect(sent[0].body.content).toContain("1 pull request without a Board item waits for over an hour");
    expect(sent[0].body.content).toContain("#520");
    expect(sent[0].body.content).not.toContain("#521");
    await ins(522, 2 * HOUR);
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    await call("/board/inbox", { cookie: m });
    await tellPending(E());
    expect(sent).toHaveLength(1);
  });
  it("names nobody and passes no @everyone, and stays quiet without a channel", async () => {
    const a = await request({ status: "new", title: "Vulken Support @everyone" });
    await age(a, 2 * HOUR);
    await tellPending({ ...E(), DISCORD_REVIEW_ID: "" });
    expect(sent).toHaveLength(0);
    await tellPending(E());
    expect(sent[0].body.content).not.toContain("@everyone");
    expect(sent[0].body.allowed_mentions).toEqual({ parse: [] });
  });
});

