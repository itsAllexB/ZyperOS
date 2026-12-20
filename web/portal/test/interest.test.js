// Interested: a developer marks what they would like to work on; everyone
// sees who is interested, and the developer keeps their picks in a tab
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, request, signedIn } from "./helpers.js";
import { toolToken, session, tool } from "./oauth-helpers.js";
beforeEach(wipe);
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
const mark = (id, c) => call(`/board/${id}/interest`, { method: "POST", cookie: c });

describe("Interested", () => {
  it("a developer marks an item; everyone sees who is interested; a second press unmarks it", async () => {
    const id = await request({ status: "accepted", title: "A photo viewer" });
    const [d] = await signedIn("tarik", { github: "tarikbc" });
    expect((await mark(id, d)).status).toBe(303);
    const page = await (await call(`/board/${id}`)).text();
    expect(page).toContain("Interested: tarik");
    expect(page).toMatch(/<b>tarik<\/b> is interested/);
    expect(await (await call(`/board/${id}`, { cookie: d })).text()).toContain("Not interested anymore");
    await mark(id, d);
    expect(await one("SELECT COUNT(*) AS n FROM interest")).toEqual({ n: 0 });
  });
  it("is for developers only", async () => {
    const id = await request({ status: "accepted" });
    const [c] = await signedIn("sami");
    expect((await mark(id, c)).status).toBe(403);
    expect(await one("SELECT COUNT(*) AS n FROM interest")).toEqual({ n: 0 });
    expect(await (await call(`/board/${id}`, { cookie: c })).text()).not.toContain("I'm interested");
  });
  it("names several, and the list shows how many look", async () => {
    const id = await request({ status: "accepted", title: "A photo viewer" });
    for (const n of ["ana", "bo", "cy"]) { const [d] = await signedIn(n, { github: n }); await mark(id, d); }
    expect(await (await call(`/board/${id}`)).text()).toContain("Interested: ana, bo and cy");
    expect(await (await call("/board")).text()).toContain("3 developers are interested");
  });
  it("a developer's Picked tab lists only their picks", async () => {
    const a = await request({ status: "accepted", title: "Picked one" });
    await request({ status: "accepted", title: "Other one" });
    const [d] = await signedIn("tarik", { github: "tarikbc" });
    await mark(a, d);
    const t = await (await call("/board?f=picked", { cookie: d })).text();
    expect(t).toContain("Picked one");
    expect(t).not.toContain("Other one");
    expect(await (await call("/board", { cookie: d })).text()).toContain('href="/board?f=picked"');
    expect(await (await call("/board")).text()).not.toContain('href="/board?f=picked"');
  });
  it("claiming clears your own mark, not the others'", async () => {
    const id = await request({ status: "accepted" });
    const [d, did] = await signedIn("tarik", { github: "tarikbc" });
    const [e] = await signedIn("ana", { github: "ana" });
    await mark(id, d); await mark(id, e);
    await call(`/board/${id}/claim`, { method: "POST", cookie: d });
    expect(await one("SELECT COUNT(*) AS n FROM interest WHERE person_id = ?", did)).toEqual({ n: 0 });
    expect(await one("SELECT COUNT(*) AS n FROM interest")).toEqual({ n: 1 });
  });
  it("my_work lists the picks for a coding tool", async () => {
    const id = await request({ status: "accepted", title: "A photo viewer" });
    const [d] = await signedIn("tarik", { github: "tarikbc" });
    await mark(id, d);
    const tok = await toolToken(d); const s = await session(tok);
    const r = await tool(tok, s.id, "my_work");
    expect(r.data.interested.map(x => x.title)).toEqual(["A photo viewer"]);
  });
  it("the list has the eye button for developers, pressed on their picks, and it returns to the list", async () => {
    const a = await request({ status: "accepted", title: "Picked one" });
    await request({ status: "accepted", title: "Other one" });
    const [d] = await signedIn("tarik", { github: "tarikbc" });
    expect((await call(`/board/${a}/interest`, { method: "POST", cookie: d, form: { return: "board" } })).headers.get("location")).toBe("/board");
    const t = await (await call("/board", { cookie: d })).text();
    expect(t).toContain(`<form method="post" action="/board/${a}/interest" class="ribform">`);
    expect(t).toMatch(/class="ribbon on" type="submit" aria-pressed="true" aria-label="Not interested anymore"/);
    expect(t).toMatch(/class="ribbon zero" type="submit" aria-pressed="false" aria-label="I&#39;m interested"/);
  });
  it("everyone else sees only how many look, and nothing where nobody does", async () => {
    const a = await request({ status: "accepted", title: "Picked one" });
    await request({ status: "accepted", title: "Other one" });
    const [d] = await signedIn("tarik", { github: "tarikbc" });
    await call(`/board/${a}/interest`, { method: "POST", cookie: d });
    const t = await (await call("/board")).text();
    expect(t).not.toContain("/interest");
    expect(t).toContain('<span class="ribbon still" title="1 developer is interested">');
    expect((t.match(/class="ribbon still"/g) || []).length).toBe(1);
  });
  it("the list shows a status tag first in the info line, but not the plain Accepted", async () => {
    await request({ status: "accepted", title: "Plain one" });
    await request({ status: "progress", title: "Moving one" });
    await request({ status: "accepted", title: "Design one", needs_design: 1 });
    const t = await (await call("/board")).text();
    expect(t).not.toContain('<span class="chip accepted">');
    expect(t).toMatch(/<span class="meta"><span class="tags"><span class="chip progress">In progress<\/span><\/span>/);
    expect(t).toContain('<span class="chip design">Needs design</span>');
  });
});

