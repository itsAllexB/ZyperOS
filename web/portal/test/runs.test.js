// rc test runs: the release's "Please test" list, a tester's report for each
// handheld, logs last, problems that become bugs, the grid and the quests.
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, person } from "./helpers.js";
import { parseTests, createRun } from "../src/runs.js";

const NOTES = `## What's new
Stuff.

## Please test

For each number, write "ok" or what went wrong.

1. **Install and start.** MENU > About says **1.1.3-rc.1**. Your games are still there.
2. **R36S Plus:** write a card with **R36S Plus-V20**. Does every screen fit?
3. **Brick and Smart Pro, nothing should change:** in an NES game, does each key work?
4. **Battery almost empty:** play down to 5%.

## Thanks
`;
const V = "1.1.3-rc.1";
const ctx = { waitUntil() {} };
let m;
beforeEach(async () => { await wipe(); [m] = await signedIn("tarik", { github: "tarikbc", maint: true }); });
afterEach(() => vi.restoreAllMocks());
const all = (sql, ...b) => env.DB.prepare(sql).bind(...b).all().then(r => r.results);
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
const testId = async n => (await one("SELECT id FROM tests WHERE version = ? AND n = ?", V, n)).id;
async function logsTicket(id, text) {
  const gz = await new Response(new Blob([new TextEncoder().encode(text)]).stream().pipeThrough(new CompressionStream("gzip"))).arrayBuffer();
  await env.MEDIA.put("tk/" + id, gz);
  await env.DB.prepare("INSERT INTO tickets (id, key, size, ip_hash, created_at) VALUES (?, ?, ?, 'x', ?)").bind(id, "tk/" + id, gz.byteLength, Date.now()).run();
}
const answer = (c, n, a, o = {}) => testId(n).then(id => call(`/board/t/${V}/answer`, { method: "POST", cookie: c, form: { hh: o.hh || "R36S", board: o.board || "R36S Plus-V20", test: String(id), answer: a, note: o.note || "" } }));

describe("the list from the release text", () => {
  it("reads each numbered test, its bold title and its text, and guesses the handhelds", () => {
    const t = parseTests(NOTES);
    expect(t.map(x => [x.n, x.title])).toEqual([[1, "Install and start"], [2, "R36S Plus"], [3, "Brick and Smart Pro, nothing should change"], [4, "Battery almost empty"]]);
    expect(t[0].body).toBe("MENU > About says 1.1.3-rc.1. Your games are still there.");
    expect(t.map(x => x.handhelds)).toEqual(["all", "R36S Plus", "TrimUI Brick, TrimUI Smart Pro", "all"]);
  });
  it("an rc with no list takes the last run's tests", async () => {
    await createRun(env, V, NOTES);
    await createRun(env, "1.1.3-rc.2", "Fixes only.");
    expect((await all("SELECT n FROM tests WHERE version = '1.1.3-rc.2' ORDER BY n")).map(x => x.n)).toEqual([1, 2, 3, 4]);
  });
});

describe("a tester's report", () => {
  beforeEach(() => createRun(env, V, NOTES));
  it("the handheld's code opens the run with its handheld picked", async () => {
    const r = await call(`/board/t?h=r36s&v=${V}&b=plus-v20`);
    expect(r.status).toBe(303);
    expect(r.headers.get("location")).toBe(`/board/t/${V}?hh=R36S&b=R36S+Plus-V20`);
  });
  it("shows only that handheld's tests, how it works, and asks to sign in to answer", async () => {
    const h = await (await call(`/board/t/${V}?hh=R36S&b=R36S+Plus-V20`)).text();
    expect(h).toContain("Install and start");
    expect(h).toContain("R36S Plus");
    expect(h).not.toContain("nothing should change");
    expect(h).toContain("How it works");
    expect(h).toContain("Sign in to answer");
  });
  it("saves each answer as it goes, and a problem's words", async () => {
    const [c, p] = await signedIn("joshua");
    await answer(c, 1, "ok");
    await answer(c, 2, "bad", { note: "The keyboard is cut off." });
    const rows = await all("SELECT a.answer, a.note FROM answers a JOIN reports r ON r.id = a.report_id WHERE r.person_id = ? ORDER BY a.test_id", p);
    expect(rows).toEqual([{ answer: "ok", note: "" }, { answer: "bad", note: "The keyboard is cut off." }]);
    const h = await (await call(`/board/t/${V}?hh=R36S&b=R36S+Plus-V20`, { cookie: c })).text();
    expect(h).toContain("2 of 3 answered");
  });
  it("refuses an answer for a test that is not for that handheld", async () => {
    const [c] = await signedIn("joshua");
    expect((await answer(c, 3, "ok")).status).toBe(400);
  });
  it("send: each problem becomes a New bug the tester follows; bones wait for the logs", async () => {
    const [c, p] = await signedIn("joshua");
    await answer(c, 1, "ok"); await answer(c, 2, "bad", { note: "The keyboard is cut off." }); await answer(c, 4, "skip");
    const r = await call(`/board/t/${V}/send`, { method: "POST", cookie: c, form: { hh: "R36S" } });
    expect(r.status).toBe(303);
    const bug = await one("SELECT id, kind, status, title, body, found_on, handheld, person_id FROM requests");
    expect(bug).toMatchObject({ kind: "bug", status: "new", found_on: V, handheld: "R36S", person_id: p });
    expect(bug.title).toBe("Test 2 on the R36S Plus-V20: R36S Plus");
    expect(bug.body).toContain("The keyboard is cut off.");
    expect(await one("SELECT 1 AS f FROM follows WHERE request_id = ? AND person_id = ?", bug.id, p)).toEqual({ f: 1 });
    expect(await all("SELECT amount, status FROM bones WHERE person_id = ? AND kind = 'answer' ORDER BY id", p)).toEqual([{ amount: 2, status: "held" }, { amount: 2, status: "held" }]);
    expect(await (await call(`/board/t/${V}?hh=R36S`, { cookie: c })).text()).toContain("Sent");
  });
  it("a problem can join a bug that is already there instead", async () => {
    const [c, p] = await signedIn("joshua");
    const known = (await env.DB.prepare("INSERT INTO requests (kind, title, status, created_at, updated_at) VALUES ('bug', 'Keyboard cut off on the Plus', 'accepted', 1, 1) RETURNING id").first()).id;
    const id = await testId(2);
    await call(`/board/t/${V}/answer`, { method: "POST", cookie: c, form: { hh: "R36S", board: "R36S Plus-V20", test: String(id), answer: "bad", note: "Cut off", same: String(known) } });
    await call(`/board/t/${V}/send`, { method: "POST", cookie: c, form: { hh: "R36S" } });
    expect((await one("SELECT COUNT(*) AS n FROM requests")).n).toBe(1);
    expect(await one("SELECT 1 AS f FROM follows WHERE request_id = ? AND person_id = ?", known, p)).toEqual({ f: 1 });
    expect((await all("SELECT text FROM events WHERE request_id = ?", known)).map(e => e.text)).toContain(`Also found in the ${V} tests, on the R36S Plus-V20`);
  });
  it("logs from the handheld's code, after testing: the report has them, and its bones count", async () => {
    const [c, p] = await signedIn("joshua");
    await answer(c, 1, "ok");
    await logsTicket("abcdefghjk", `Version: ${V}\nHandheld: R36S`);
    const r = await call(`/board/t?h=r36s&v=${V}&b=plus-v20&t=abcdefghjk`, { cookie: c });
    expect(r.headers.get("location")).toBe(`/board/t/${V}/review?hh=R36S`);
    const rep = await one("SELECT logs_key, logs_size FROM reports WHERE person_id = ?", p);
    expect(rep.logs_size).toBeGreaterThan(10);
    expect(await env.MEDIA.get(rep.logs_key)).not.toBe(null);
    await call(`/board/t/${V}/send`, { method: "POST", cookie: c, form: { hh: "R36S" } });
    expect(await all("SELECT status FROM bones WHERE person_id = ? AND kind = 'answer'", p)).toEqual([{ status: "ok" }]);
  });
  it("logs that do not name this rc join the report, but its bones wait for a maintainer", async () => {
    const [c, p] = await signedIn("joshua");
    await answer(c, 1, "ok");
    await logsTicket("abcdefghjk", "Version: 1.1.1\n");
    await call(`/board/t?h=r36s&v=${V}&b=plus-v20&t=abcdefghjk`, { cookie: c });
    await call(`/board/t/${V}/send`, { method: "POST", cookie: c, form: { hh: "R36S" } });
    expect(await all("SELECT status FROM bones WHERE person_id = ? AND kind = 'answer'", p)).toEqual([{ status: "held" }]);
    expect(await (await call("/board/inbox", { cookie: m })).text()).toContain("/report/");
  });
  it("one person attaches logs to 10 reports a day at most", async () => {
    const [c, p] = await signedIn("joshua");
    for (let i = 0; i < 10; i++) await env.DB.prepare("INSERT INTO reports (version, person_id, handheld, created_at, logs_key, logs_at) VALUES (?, ?, ?, 1, 'k', ?)").bind(V, p, "H" + i, Date.now()).run();
    await answer(c, 1, "ok");
    await logsTicket("abcdefghjk", `Version: ${V}`);
    await call(`/board/t?h=r36s&v=${V}&b=plus-v20&t=abcdefghjk`, { cookie: c });
    expect((await one("SELECT logs_key FROM reports WHERE person_id = ? AND handheld = 'R36S'", p)).logs_key).toBe(null);
  });
  it("a board that is not one of the handheld's is not kept", async () => {
    const [c, p] = await signedIn("joshua");
    await answer(c, 1, "ok", { board: "My own words" });
    expect((await one("SELECT board FROM reports WHERE person_id = ?", p)).board).toBe(null);
  });
  it("logs for another rc do not join this report", async () => {
    const [c, p] = await signedIn("joshua");
    await answer(c, 1, "ok");
    await env.DB.prepare("INSERT INTO tickets (id, key, size, ip_hash, created_at) VALUES ('abcdefghjk', 'tk/x', 3, 'x', ?)").bind(Date.now()).run();
    await call(`/board/t?h=r36s&v=1.1.2&b=plus-v20&t=abcdefghjk`, { cookie: c });
    expect((await one("SELECT logs_key FROM reports WHERE person_id = ?", p)).logs_key).toBe(null);
  });
  it("a report without logs waits for a maintainer, who counts its bones", async () => {
    const [c, p] = await signedIn("joshua");
    await answer(c, 1, "ok");
    await call(`/board/t/${V}/send`, { method: "POST", cookie: c, form: { hh: "R36S" } });
    const rep = await one("SELECT id FROM reports WHERE person_id = ?", p);
    expect(await (await call("/board/inbox", { cookie: m })).text()).toContain(`/board/t/${V}/report/${rep.id}`);
    await call(`/board/t/${V}/report/${rep.id}/count`, { method: "POST", cookie: m });
    expect(await all("SELECT status FROM bones WHERE person_id = ? AND kind = 'answer'", p)).toEqual([{ status: "ok" }]);
  });
  it("a test a sent report left open on that handheld earns double for whoever fills it (a fetch quest)", async () => {
    const [a, pa] = await signedIn("first"); const [b, pb] = await signedIn("second");
    await answer(a, 1, "ok");
    await call(`/board/t/${V}/send`, { method: "POST", cookie: a, form: { hh: "R36S" } });
    await answer(b, 1, "ok"); await answer(b, 4, "ok");
    await call(`/board/t/${V}/send`, { method: "POST", cookie: b, form: { hh: "R36S" } });
    expect((await all("SELECT amount FROM bones WHERE person_id = ? ORDER BY ref", pa)).map(x => x.amount)).toEqual([2]);
    expect((await all("SELECT amount FROM bones WHERE person_id = ? ORDER BY ref", pb)).map(x => x.amount)).toEqual([2, 4]);
  });
  it("a problem that a maintainer accepts as a bug pays 15 more", async () => {
    const [c, p] = await signedIn("joshua");
    await answer(c, 2, "bad", { note: "Cut off" });
    await call(`/board/t/${V}/send`, { method: "POST", cookie: c, form: { hh: "R36S" } });
    const bug = (await one("SELECT id FROM requests")).id;
    await call(`/board/inbox/${bug}/accept`, { method: "POST", cookie: m });
    expect((await all("SELECT kind, amount FROM bones WHERE person_id = ? AND kind IN ('problem_bug', 'bug_ok')", p)).map(x => [x.kind, x.amount])).toEqual([["bug_ok", 10], ["problem_bug", 15]]);
  });
});

describe("for maintainers", () => {
  beforeEach(() => createRun(env, V, NOTES));
  it("the grid counts answers by test and handheld; everyone sees counts", async () => {
    const [c] = await signedIn("joshua");
    await answer(c, 1, "ok"); await answer(c, 2, "bad");
    await call(`/board/t/${V}/send`, { method: "POST", cookie: c, form: { hh: "R36S" } });
    const g = await (await call(`/board/t/${V}/grid`)).text();
    expect(g).toMatch(/<td class="ok"[^>]*>1<\/td>/);
    expect(g).toMatch(/<td class="bad"[^>]*>1<\/td>/);
  });
  it("edits a test's handhelds, and nobody else may", async () => {
    const id = await testId(4);
    const [c] = await signedIn("joshua");
    expect((await call(`/board/t/${V}/edit`, { cookie: c })).status).toBe(404);
    await call(`/board/t/${V}/edit`, { method: "POST", cookie: m, form: { id: String(id), title: "Battery almost empty", body: "Play down to 5%.", handhelds: "GKD Pixel 2" } });
    expect((await one("SELECT handhelds FROM tests WHERE id = ?", id)).handhelds).toBe("GKD Pixel 2");
  });
  it("an rc's release makes its run", async () => {
    await wipe();
    const SECRET = "s";
    vi.spyOn(globalThis, "fetch").mockImplementation(async url => String(url).includes("/releases") ? Response.json([]) : new Response("{}"));
    const body = JSON.stringify({ action: "published", release: { tag_name: "v1.1.4-rc.1", prerelease: true, draft: false, published_at: new Date().toISOString(), body: NOTES } });
    const k = await crypto.subtle.importKey("raw", new TextEncoder().encode(SECRET), { name: "HMAC", hash: "SHA-256" }, false, ["sign"]);
    const sig = "sha256=" + [...new Uint8Array(await crypto.subtle.sign("HMAC", k, new TextEncoder().encode(body)))].map(b => b.toString(16).padStart(2, "0")).join("");
    const worker = (await import("../src/index.js")).default;
    await worker.fetch(new Request("https://zyperos.com/board/hooks/github", { method: "POST", body, headers: { "X-GitHub-Event": "release", "X-GitHub-Delivery": "r1", "X-Hub-Signature-256": sig } }),
      { ...env, ORIGIN: "https://zyperos.com", GITHUB_WEBHOOK_SECRET: SECRET, GITHUB_TOKEN: "t" }, ctx);
    expect((await one("SELECT COUNT(*) AS n FROM tests WHERE version = '1.1.4-rc.1'")).n).toBe(4);
  });
});
