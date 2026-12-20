// A reporter who finds it was not a bug takes it down: at once when it is
// theirs alone, or as an ask a maintainer decides when others share it
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request, person, vote } from "./helpers.js";
import { setStatus } from "../src/db.js";

beforeEach(wipe);
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
const text = async r => (await r).text();
const down = (id, cookie, why = "setup", note = "") => call(`/board/${id}/take-down`, { method: "POST", cookie, form: { why, note } });

describe("taking it down", () => {
  it("the reporter alone closes it with a reason; it stays readable as closed", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: p });
    expect(await text(call(`/board/${id}`, { cookie: c }))).toContain("Not a bug after all?");
    const r = await down(id, c, "setup", "It was a fake card.");
    expect(r.status).toBe(303);
    const row = await one("SELECT status, close_reason, taken_down_from FROM requests WHERE id = ?", id);
    expect(row).toEqual({ status: "closed", close_reason: "The reporter took it down: it was their card, setup or settings", taken_down_from: "accepted" });
    const t = await text(call(`/board/${id}`));
    expect(t).toContain('<p class="closed">The reporter took it down: it was their card, setup or settings</p>');
    expect(t).toContain("It was a fake card.");
  });
  it("opens again within 30 days, to the step it left", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: p });
    await down(id, c, "works");
    expect(await text(call(`/board/${id}`, { cookie: c }))).toContain("Open it again");
    await call(`/board/${id}/reopen`, { method: "POST", cookie: c });
    expect(await one("SELECT status, close_reason FROM requests WHERE id = ?", id)).toEqual({ status: "accepted", close_reason: null });
    await down(id, c, "works");
    await env.DB.prepare("UPDATE requests SET updated_at = ? WHERE id = ?").bind(Date.now() - 31 * 86400000, id).run();
    expect((await call(`/board/${id}/reopen`, { method: "POST", cookie: c })).status).toBe(403);
  });
  it("cannot open again after a maintainer closed it later", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: p });
    await down(id, c, "works");
    await setStatus(env.DB, id, "accepted", "Opened by a maintainer");
    await setStatus(env.DB, id, "closed", "Closed: not planned", { close_reason: "Not planned" });
    expect((await call(`/board/${id}/reopen`, { method: "POST", cookie: c })).status).toBe(403);
  });
  it("only the reporter, only before Ready to test, only with one of the reasons", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: p });
    const [s] = await signedIn("stranger");
    expect((await down(id, s)).status).toBe(403);
    expect((await down(id, c, "because")).status).toBe(400);
    const ready = await request({ status: "ready", kind: "bug", person_id: p });
    expect(await text(call(`/board/${ready}`, { cookie: c }))).not.toContain("Not a bug after all?");
    expect((await down(ready, c)).status).toBe(403);
    expect((await one("SELECT COUNT(*) AS n FROM requests WHERE status = 'closed'")).n).toBe(0);
  });
  it("an idea has its own reasons", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "new", kind: "idea", person_id: p });
    const t = await text(call(`/board/${id}`, { cookie: c }));
    expect(t).toContain("Do not need it now?");
    expect(t).toContain("ZyperOS does it already");
    await down(id, c, "exists");
    expect((await one("SELECT close_reason FROM requests WHERE id = ?", id)).close_reason).toBe("The reporter took it down: ZyperOS does it already");
  });
});

describe("when others share it", () => {
  it("becomes an ask: those who voted hear it, maintainers see it to review, and decide", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: p });
    const v = await person("v"); await vote(id, v);
    await down(id, c, "setup");
    expect(await one("SELECT status, close_ask FROM requests WHERE id = ?", id)).toEqual({ status: "accepted", close_ask: "setup" });
    expect((await one("SELECT text FROM updates WHERE person_id = ?", v)).text)
      .toBe(`sami, who posted #${id}, thinks it was their card, setup or settings. If it still happens to you, say so in a comment.`);
    expect(await text(call(`/board/${id}`))).toContain("The reporter asks to close it");
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    expect(await text(call("/board", { cookie: m }))).toMatch(/To review <b>1<\/b>/);
    expect(await text(call("/board/inbox", { cookie: m }))).toContain("Asks to close");
    await call(`/board/${id}/close-ask`, { method: "POST", cookie: m, form: { decide: "keep" } });
    expect(await one("SELECT status, close_ask FROM requests WHERE id = ?", id)).toEqual({ status: "accepted", close_ask: null });
    // A week later the reporter may ask again
    await env.DB.prepare("UPDATE events SET created_at = ? WHERE text LIKE '% kept it open'").bind(Date.now() - 8 * 86400000).run();
    await down(id, c, "setup");
    await call(`/board/${id}/close-ask`, { method: "POST", cookie: m, form: { decide: "close" } });
    expect(await one("SELECT status, close_reason FROM requests WHERE id = ?", id)).toEqual({ status: "closed", close_reason: "The reporter says it was their card, setup or settings" });
  });
  it("a developer's claim or someone else's comment also makes it shared", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "progress", kind: "bug", person_id: p });
    const o = await person("o");
    await env.DB.prepare("INSERT INTO comments (request_id, person_id, body, is_dev, created_at) VALUES (?, ?, 'same here on V22', 0, 1)").bind(id, o).run();
    await down(id, c, "works");
    expect((await one("SELECT status FROM requests WHERE id = ?", id)).status).toBe("progress");
  });
});

describe("where it shows", () => {
  it("the reporter's form comes after the comments; the ask's notice comes before the text", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: p, body: "The body text" });
    let t = await text(call(`/board/${id}`, { cookie: c }));
    expect(t.indexOf("Not a bug after all?")).toBeGreaterThan(t.indexOf('id="comments"') > 0 ? t.indexOf('id="comments"') : t.indexOf("Comments"));
    await vote(id, await person("v"));
    await down(id, c, "works");
    t = await text(call(`/board/${id}`));
    expect(t.indexOf("The reporter asks to close it")).toBeLessThan(t.indexOf('<p class="body">The body text'));
  });
});

describe("abuse", () => {
  it("a blocked reporter can neither take down nor open again", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: p });
    const id2 = await request({ status: "accepted", kind: "bug", person_id: p });
    await down(id2, c, "works");
    await env.DB.prepare("UPDATE people SET blocked = 1 WHERE id = ?").bind(p).run();
    expect((await down(id, c)).status).toBe(403);
    expect((await call(`/board/${id2}/reopen`, { method: "POST", cookie: c })).status).toBe(403);
    expect((await one("SELECT status FROM requests WHERE id = ?", id)).status).toBe("accepted");
  });
  it("after a maintainer keeps it open, the same ask waits 7 days", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: p });
    await vote(id, await person("v"));
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    await down(id, c, "setup");
    await call(`/board/${id}/close-ask`, { method: "POST", cookie: m, form: { decide: "keep" } });
    expect((await down(id, c, "setup")).status).toBe(429);
    expect((await one("SELECT close_ask FROM requests WHERE id = ?", id)).close_ask).toBe(null);
  });
});
