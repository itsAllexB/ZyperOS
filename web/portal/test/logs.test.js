// Logs on a bug: added any time by the people it affects, seen by them and
// developers only, asked for by a developer, with how to get them
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import worker from "../src/index.js";
import { wipe, call, signedIn, request, person, vote } from "./helpers.js";
import { tarGz, zip } from "./fixtures.js";

beforeEach(wipe);
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
const GZ = [0x1f, 0x8b, 0x08, 0], ZIP = [0x50, 0x4b, 0x03, 0x04];
// Real archives (the checks read inside them); other bytes padded to the size
const GZB = await tarGz(["zyperos-logs/boot.log", "zyperos-logs/about.txt"]), ZIPB = zip(["logs/boot.log"]);
const file = (bytes, name, size) => {
  const real = bytes === GZ ? GZB : bytes === ZIP ? ZIPB : null;
  if (real && !size) return new File([real], name);
  const b = new Uint8Array(size || 2000); if (Array.isArray(bytes)) b.set(real || bytes); else b.set(new TextEncoder().encode(bytes)); return new File([b], name);
};
const textFile = (s, name) => new File([new TextEncoder().encode(s)], name);
async function addLog(id, cookie, f) {
  const fd = new FormData(); fd.append("file", f);
  return worker.fetch(new Request(`https://zyperos.com/board/${id}/logs`, { method: "POST", body: fd, headers: { Origin: "https://zyperos.com", Cookie: cookie } }),
    { ...env, ORIGIN: "https://zyperos.com" }, { waitUntil() {} });
}
const get = (path, cookie) => worker.fetch(new Request("https://zyperos.com" + path, { headers: cookie ? { Cookie: cookie } : {} }), { ...env, ORIGIN: "https://zyperos.com" }, { waitUntil() {} });

describe("adding logs", () => {
  it("the reporter adds the Download logs file, a .gz, a .zip or a text log", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: p });
    for (const f of [file(GZ, "zyperos-logs.tar.gz"), file(ZIP, "logs.zip"), textFile("boot ok\nwifi up\n", "zyperos-setup.txt")]) expect((await addLog(id, c, f)).status).toBe(303);
    expect((await env.DB.prepare("SELECT name FROM media WHERE kind = 'log' ORDER BY created_at").all()).results.map(r => r.name)).toEqual(["zyperos-logs.tar.gz", "logs.zip", "zyperos-setup.txt"]);
  });
  it("someone with the same bug (voted or follows) can add theirs, later too; a stranger cannot", async () => {
    const id = await request({ status: "progress", kind: "bug" });
    const [v, vid] = await signedIn("voter");
    await vote(id, vid);
    expect((await addLog(id, v, file(GZ, "mine.tar.gz"))).status).toBe(303);
    const [s] = await signedIn("stranger");
    expect((await addLog(id, s, file(GZ, "x.tar.gz"))).status).toBe(403);
  });
  it("refuses an HTML page, a binary that is not an archive, 11 MB, and an 11th log", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: p });
    expect((await addLog(id, c, file([0x7f, 0x45, 0x4c, 0x46, 0, 0, 0], "a.log"))).status).toBe(400);
    expect((await addLog(id, c, file(GZ, "big.tar.gz", 11 * 1024 * 1024))).status).toBe(400);
    for (let i = 0; i < 10; i++) await addLog(id, c, file(GZ, `l${i}.tar.gz`));
    const r = await addLog(id, c, file(GZ, "one-more.tar.gz"));
    expect(r.status).toBe(400);
    expect(await r.text()).toContain("10 log files");
  });
  it("cleans the file name", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: p });
    await addLog(id, c, file(GZ, "../../<script>logs.tar.gz"));
    expect((await one("SELECT name FROM media WHERE kind = 'log'")).name).toBe("script-logs.tar.gz");
  });
});

describe("who sees logs", () => {
  it("the uploader and developers download them, as a file; the public sees only that they exist", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: p });
    await addLog(id, c, textFile("<html><script>alert(1)</script>", "x.log"));
    const key = (await one("SELECT key FROM media WHERE kind = 'log'")).key;
    const mine = await get("/board/media/" + key, c);
    expect(mine.status).toBe(200);
    expect(mine.headers.get("content-disposition")).toBe('attachment; filename="x.log"');
    expect(mine.headers.get("content-type")).toBe("application/octet-stream");
    expect(mine.headers.get("cache-control")).toBe("private, no-store");
    const [d, did] = await signedIn("kai", { github: "kai-dev" });
    expect((await get("/board/media/" + key, d)).status).toBe(404);
    await env.DB.batch([env.DB.prepare("INSERT INTO claims (request_id, approved, last_activity, created_at) VALUES (?, 1, 1, 1)").bind(id),
      env.DB.prepare("INSERT INTO claim_people (request_id, person_id) VALUES (?, ?)").bind(id, did)]);
    expect((await get("/board/media/" + key, d)).status).toBe(200);
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    expect((await get("/board/media/" + key, m)).status).toBe(200);
    expect((await get("/board/media/" + key)).status).toBe(404);
    const [s] = await signedIn("other");
    expect((await get("/board/media/" + key, s)).status).toBe(404);
    const page = await (await get(`/board/${id}`)).text();
    expect(page).toContain("1 log file");
    expect(page).not.toContain(key);
  });
});

describe("how to get them, and asking for them", () => {
  it("a bug's page says how to get your logs; the form says logs come after Send", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: p });
    const t = await (await get(`/board/${id}`, c)).text();
    expect(t).toContain("How to get your logs");
    expect(t).toContain("Download logs");
    expect(t).toContain("Last Restart");
    expect(await (await call("/board/new?kind=bug")).text()).toContain("Your logs and pictures, after you send");
  });
});

describe("signed out", () => {
  it("a bug shows how to get logs and a way to sign in to add them", async () => {
    const id = await request({ status: "accepted", kind: "bug" });
    const t = await (await get(`/board/${id}`)).text();
    expect(t).toContain("How to get your logs");
    expect(t).toContain("Sign in to add your logs");
  });
});

describe("who reads the logs: a developer's GitHub account 30 days old, or let in", () => {
  async function bugWithLog(opts = {}) {
    const [rc, rp] = await signedIn("reporter");
    const id = await request({ status: "accepted", kind: "bug", person_id: rp, needs_design: opts.design ? 1 : 0 });
    await addLog(id, rc, file(GZ, "zyperos-logs.tar.gz"));
    const key = (await one("SELECT key FROM media WHERE kind = 'log'")).key;
    return { id, key, rc };
  }
  const claim = (id, c) => call(`/board/${id}/claim`, { method: "POST", cookie: c });
  it("a developer on the claim with an older GitHub account reads them, and the reporter sees who did", async () => {
    const { id, key, rc } = await bugWithLog();
    const [d] = await signedIn("olddev", { github: "olddev" });
    await claim(id, d);
    expect((await get(`/board/media/${key}`, d)).status).toBe(200);
    expect(await (await get(`/board/${id}`, rc)).text()).toContain("Downloaded by olddev");
  });
  it("a new GitHub account is told why and when, and a maintainer can let it in", async () => {
    const { id, key } = await bugWithLog();
    const [d, did] = await signedIn("newdev", { github: "newdev", githubDays: 10 });
    await claim(id, d);
    const r = await get(`/board/media/${key}`, d);
    expect(r.status).toBe(403);
    expect(await r.text()).toContain("Logs open for developers whose GitHub account is 30 days old, or once a maintainer lets you in. Yours is 10 days old.");
    expect(await (await get(`/board/${id}`, d)).text()).toContain("Logs open for developers whose GitHub account is 30 days old");
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    expect(await (await get(`/board/${id}`, m)).text()).toContain("Let newdev read logs");
    expect((await call(`/board/${id}/logs/allow`, { method: "POST", cookie: m, form: { person: String(did) } })).status).toBe(303);
    expect((await get(`/board/media/${key}`, d)).status).toBe(200);
  });
  it("a claim still waiting for a maintainer opens no logs, and says so", async () => {
    const { id, key } = await bugWithLog({ design: true });
    const [d] = await signedIn("olddev", { github: "olddev" });
    await claim(id, d);
    const r = await get(`/board/media/${key}`, d);
    expect(r.status).toBe(403);
    expect(await r.text()).toContain("The logs open once a maintainer approves your claim.");
  });
  it("only a maintainer lets someone in", async () => {
    const { id } = await bugWithLog();
    const [d, did] = await signedIn("newdev", { github: "newdev", githubDays: 10 });
    expect((await call(`/board/${id}/logs/allow`, { method: "POST", cookie: d, form: { person: String(did) } })).status).toBe(404);
    expect(await one("SELECT logs_ok FROM people WHERE id = ?", did)).toEqual({ logs_ok: 0 });
  });
});

