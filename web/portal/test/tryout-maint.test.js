// What the try-out walk-through found for maintainers and developers
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request, person } from "./helpers.js";

let m, reporter, rc;
beforeEach(async () => {
  await wipe();
  [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
  [rc, reporter] = await signedIn("sami");
});
const text = async r => (await r).text();
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
const post = (path, form = {}, cookie = m) => call(path, { method: "POST", cookie, form });

describe("7: a maintainer fixes and closes any request", () => {
  it("the request page offers Edit, Close, Merge into and Hide", async () => {
    const id = await request({ status: "accepted", person_id: reporter });
    const t = await text(call(`/board/${id}`, { cookie: m }));
    for (const s of [`/board/${id}/edit`, `/board/inbox/${id}/close?back=1`, `/board/inbox/${id}/merge?back=1`, `action="/board/inbox/${id}/hide"`]) expect(t).toContain(s);
    expect(await text(call(`/board/${id}`, { cookie: rc }))).not.toContain(`/board/${id}/edit`);
  });
  it("edit changes title, text, kind and handheld, maintainers only", async () => {
    const id = await request({ status: "accepted", title: "black scren", person_id: reporter });
    expect((await post(`/board/${id}/edit`, { title: "x" }, rc)).status).toBe(404);
    const form = await text(call(`/board/${id}/edit`, { cookie: m }));
    expect(form).toContain('value="black scren"');
    const r = await post(`/board/${id}/edit`, { title: "Black screen after sleep", body: "Steps here", kind: "bug", handheld: "R36S" });
    expect(r.headers.get("location")).toBe(`/board/${id}`);
    expect(await one("SELECT title, body, kind, handheld FROM requests WHERE id = ?", id)).toEqual({ title: "Black screen after sleep", body: "Steps here", kind: "bug", handheld: "R36S" });
  });
  it("closing from the request page comes back to it", async () => {
    const id = await request({ status: "accepted", person_id: reporter });
    const r = await post(`/board/inbox/${id}/close`, { reason: "Not planned: it does not fit ZyperOS", back: "1" });
    expect(r.headers.get("location")).toBe(`/board/${id}`);
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "closed" });
  });
  it("a maintainer hides a comment; nobody else can", async () => {
    const id = await request({ status: "accepted" });
    await post(`/board/${id}/comment`, { body: "rude words here" }, rc);
    const cid = (await one("SELECT id FROM comments")).id;
    expect((await post(`/board/comment/${cid}/hide`, {}, rc)).status).toBe(404);
    await post(`/board/comment/${cid}/hide`);
    expect(await text(call(`/board/${id}`))).not.toContain("rude words here");
  });
});

describe("8: developers see how to link a PR", () => {
  it("the line to put in a PR, with a copy button", async () => {
    const id = await request({ status: "accepted" });
    const [d] = await signedIn("kai", { github: "kai-dev" });
    const t = await text(call(`/board/${id}`, { cookie: d }));
    expect(t).toContain(`Fixes zyperos.com/board/${id}`);
    expect(t).toContain("data-copy");
    expect(await text(call(`/board/${id}`, { cookie: rc }))).not.toContain("data-copy");
  });
});

describe("13: a merged post is not lost", () => {
  it("its old link says where it went, and its text shows under Also reported", async () => {
    const into = await request({ status: "accepted", title: "Screen stays black after sleep" });
    const id = await request({ title: "black screen on R36S", body: "Happens every time on my R36S", handheld: "R36S", person_id: reporter });
    await post(`/board/inbox/${id}/merge/${into}`);
    const r = await call(`/board/${id}`);
    expect(r.headers.get("location")).toBe(`/board/${into}?merged=${id}`);
    const t = await text(call(`/board/${into}?merged=${id}`));
    expect(t).toContain(`#${id} joined this request.`);
    expect(t).toContain("Also reported");
    expect(t).toContain("Happens every time on my R36S");
  });
});

describe("14: the New list says what the account age is", () => {
  it("Discord gives the account's age; others say time on the board", async () => {
    await env.DB.prepare("UPDATE people SET discord_created_at = ? WHERE id = ?").bind(Date.now() - 3 * 365 * 86400000, reporter).run();
    await request({ person_id: reporter });
    expect(await text(call("/board/inbox", { cookie: m }))).toContain("Discord account 3 years old");
    await env.DB.prepare("UPDATE requests SET status = 'accepted'").run();
    const g = await person("gh");
    await request({ person_id: g });
    expect(await text(call("/board/inbox", { cookie: m }))).toMatch(/on the board for \d+ minutes?/);
  });
});

describe("18, 19: done lines can go; the area select has a label", () => {
  it("remove button and Area label", async () => {
    const id = await request({ status: "accepted" });
    await post(`/board/${id}/done`, { add: "Works on the R36S" });
    const t = await text(call(`/board/${id}`, { cookie: m }));
    expect(t).toMatch(/name="remove" value="\d+"/);
    expect(t).toContain('<label for="area">Area</label>');
  });
});

describe("13b: Also reported leaves out what was hidden or blocked", () => {
  it("a blocked author's merged post does not show", async () => {
    const into = await request({ status: "accepted", title: "Into" });
    const spammer = await person("spam");
    const id = await request({ title: "spammy", body: "buy stuff here", person_id: spammer });
    await post(`/board/inbox/${id}/merge/${into}`);
    await env.DB.prepare("UPDATE people SET blocked = 1 WHERE id = ?").bind(spammer).run();
    expect(await text(call(`/board/${into}`))).not.toContain("buy stuff here");
  });
});
