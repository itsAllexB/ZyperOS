// Duplicates: "This is mine too" joins an item with your details and logs;
// a merged report's logs and pictures show on the item it joined.
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request } from "./helpers.js";

beforeEach(wipe);
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
const FORM = { kind: "bug", title: "Wi-Fi drops after sleep", body: "After sleep the Wi-Fi is gone.", handheld: "R36S", found_on: "1.1.1" };

describe("This is mine too", () => {
  it("is offered on each similar item, and joins it: vote and follow at once; the post waits in New to be merged", async () => {
    const [c, p] = await signedIn("joshua");
    const t = await request({ status: "accepted", kind: "bug", title: "Wi-Fi drops after sleep on the R36S" });
    const sim = await (await call("/board/new", { method: "POST", cookie: c, form: FORM })).text();
    expect(sim).toContain("This is mine too");
    expect(sim).toContain(`name="join" value="${t}"`);
    const r = await call("/board/new", { method: "POST", cookie: c, form: { ...FORM, confirm: "new", join: String(t) } });
    expect(r.headers.get("location")).toMatch(new RegExp(`^/board/${t}\\?joined=\\d+$`));
    const child = await one("SELECT id, status, merged_into FROM requests WHERE id != ?", t);
    expect(child).toMatchObject({ status: "new", merged_into: t });
    expect(await one("SELECT 1 AS v FROM votes WHERE request_id = ? AND person_id = ?", t, p)).toEqual({ v: 1 });
    expect(await one("SELECT 1 AS f FROM follows WHERE request_id = ? AND person_id = ?", t, p)).toEqual({ f: 1 });
    // Nobody else reads its words until a maintainer or moderator merges it
    expect(await (await call(`/board/${t}`)).text()).not.toContain("Also reported");
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    expect(await (await call("/board/inbox", { cookie: m })).text()).toContain(`Wants to join #${t}`);
    await call(`/board/inbox/${child.id}/merge/${t}`, { method: "POST", cookie: m });
    expect(await (await call(`/board/${t}`)).text()).toContain("Also reported");
  });
  it("joins only an item the Board offered: same kind, open, similar", async () => {
    const [c] = await signedIn("joshua");
    const other = await request({ status: "accepted", kind: "bug", title: "Battery icon colors" });
    await call("/board/new", { method: "POST", cookie: c, form: { ...FORM, confirm: "new", join: String(other) } });
    expect((await one("SELECT merged_into FROM requests WHERE id != ?", other)).merged_into).toBe(null);
  });
  it("joins only an item that is still open", async () => {
    const [c] = await signedIn("joshua");
    const t = await request({ status: "closed", kind: "bug", title: "Wi-Fi drops after sleep on the R36S" });
    const r = await call("/board/new", { method: "POST", cookie: c, form: { ...FORM, confirm: "new", join: String(t) } });
    expect((await one("SELECT status FROM requests WHERE id != ?", t)).status).toBe("new");
    expect(r.headers.get("location")).toMatch(/\?sent=1$/);
  });
});

describe("a merged report's logs and pictures", () => {
  it("show on the item it joined, for whoever reads that item's logs", async () => {
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const [, rep] = await signedIn("rep");
    const t = await request({ status: "accepted", kind: "bug" });
    const d = await request({ status: "new", kind: "bug", person_id: rep });
    await env.MEDIA.put(`l/${d}/x-zyperos-logs.tar.gz`, new Uint8Array([1, 2, 3]));
    await env.DB.prepare("INSERT INTO media (key, request_id, person_id, type, size, slot, kind, name, created_at) VALUES (?, ?, ?, 'application/octet-stream', 3, 100, 'log', 'zyperos-logs.tar.gz', 1)").bind(`l/${d}/x-zyperos-logs.tar.gz`, d, rep).run();
    await env.DB.prepare("INSERT INTO media (key, request_id, person_id, type, size, slot, created_at) VALUES (?, ?, ?, 'image/png', 3, 0, 1)").bind(`r/${d}/pic.png`, d, rep).run();
    await call(`/board/inbox/${d}/merge/${t}`, { method: "POST", cookie: m });
    const h = await (await call(`/board/${t}`, { cookie: m })).text();
    expect(h).toContain(`/board/media/l/${d}/x-zyperos-logs.tar.gz`);
    expect(h).toContain(`from #${d}`);
    expect(h).toContain(`/board/media/r/${d}/pic.png`);
    const [dev, devId] = await signedIn("dev", { github: "dev1" });
    await env.DB.prepare("INSERT INTO claims (request_id, approved, last_activity, created_at) VALUES (?, 1, ?, ?)").bind(t, Date.now(), Date.now()).run();
    await env.DB.prepare("INSERT INTO claim_people (request_id, person_id) VALUES (?, ?)").bind(t, devId).run();
    expect((await call(`/board/media/l/${d}/x-zyperos-logs.tar.gz`, { cookie: dev })).status).toBe(200);
  });
});
