// A paragraph cannot hold a form, a list or another block: the browser ends
// the paragraph there, and the page's layout breaks (a comment's Hide form
// left an empty line above each comment)
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request, person, vote } from "./helpers.js";

beforeEach(wipe);
const BLOCK = /<(form|div|ul|ol|dl|section|article|aside|h[1-6]|table|details|fieldset|p)\b/;
function blocksInP(t) {
  const bad = [];
  for (const m of t.matchAll(/<p\b[^>]*>/g)) {
    const rest = t.slice(m.index + m[0].length), end = rest.indexOf("</p>");
    const inner = end < 0 ? rest.slice(0, 200) : rest.slice(0, end);
    const b = inner.match(BLOCK);
    if (b) bad.push(m[0] + inner.slice(0, b.index + 20));
  }
  return bad;
}

describe("no block inside a paragraph", () => {
  it("on every main page, signed out, as a reporter and as a maintainer", async () => {
    const [m, mid] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const [c, rid] = await signedIn("sami");
    const id = await request({ status: "progress", kind: "bug", person_id: rid, handheld: "R36S" });
    await vote(id, await person("v"));
    await env.DB.prepare("INSERT INTO comments (request_id, person_id, body, is_dev, created_at) VALUES (?, ?, 'It wakes black.', 0, 1)").bind(id, rid).run();
    await env.DB.prepare("INSERT INTO comments (request_id, person_id, body, is_dev, created_at) VALUES (?, ?, 'Looking at it.', 1, 2)").bind(id, mid).run();
    const closed = await request({ status: "closed" });
    const fresh = await request({ person_id: rid });
    const pages = [["/board"], ["/board/new"], ["/board/new?kind=bug"], ["/board/new?kind=idea"], ["/board/signin"], ["/board/privacy"], ["/board/developers"],
      [`/board/${id}`], [`/board/${id}`, c], [`/board/${id}`, m], [`/board/${closed}`, m], [`/board/${fresh}`, m], ["/board/me", c], ["/board/me", m],
      ["/board/updates", c], ["/board/inbox", m], [`/board/${id}/edit`, m]];
    for (const [path, cookie] of pages) {
      const r = await call(path, { cookie });
      expect(blocksInP(await r.text()), `${path} ${cookie === m ? "maintainer" : cookie ? "reporter" : "signed out"}`).toEqual([]);
    }
  });
});
