// Comments: a Helpful vote (up only) and up to 3 pictures.
import "../public/board/board.js";
const ZB = globalThis.ZB;
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import worker from "../src/index.js";
import { wipe, call, signedIn, request } from "./helpers.js";
import { jpeg, png } from "./fixtures.js";

beforeEach(wipe);
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
const page = async (id, cookie) => (await call(`/board/${id}`, { cookie })).text();
async function comment(id, cookie, body, files = []) {
  const fd = new FormData(); fd.append("body", body);
  for (const f of files) fd.append("pics", f);
  return worker.fetch(new Request(`https://zyperos.com/board/${id}/comment`, { method: "POST", body: fd, headers: { Origin: "https://zyperos.com", Cookie: cookie } }),
    { ...env, ORIGIN: "https://zyperos.com" }, { waitUntil() {} });
}
const pic = (bytes, name = "a.jpg", type = "image/jpeg") => new File([bytes], name, { type });

describe("the comment box and the Helpful pill", () => {
  it("Helpful is a pill in the name row; your own comment shows its count, without a button", async () => {
    const [a] = await signedIn("author"); const [b] = await signedIn("reader");
    const id = await request({ status: "accepted" });
    await comment(id, a, "Holding SELECT fixes it.");
    const cid = (await one("SELECT id FROM comments")).id;
    expect(await page(id, b)).toMatch(/<div class="who"><b>author<\/b>.*<form method="post" action="\/board\/comment\/\d+\/helpful" class="hpf"><button class="hp" aria-pressed="false" aria-label="Helpful, 0">/);
    await call(`/board/comment/${cid}/helpful`, { method: "POST", cookie: b });
    const own = await page(id, a);
    expect(own).toMatch(/<span class="hp own" title="Your comment">.*Helpful · 1<\/span>/);
    expect(own).not.toContain('class="hpf"');
  });
  it("the box has a picture button, the picture count and Comment in one row", async () => {
    const [a] = await signedIn("author");
    const id = await request({ status: "accepted" });
    const h = await page(id, a);
    expect(h).toContain('class="composer"');
    expect(h).toContain('<div class="thumbs" data-thumbs hidden></div>');
    expect(h).toMatch(/<div class="ctools"><label class="iconbtn" for="cpics" title="Add pictures or a video"><svg[^]*?<\/svg><span class="sr">Add pictures or a video<\/span><\/label>/);
    expect(h).toContain('<input id="cpics" class="sr" type="file" name="pics" accept="image/jpeg,image/png,image/webp,video/mp4,video/quicktime,video/webm" multiple>');
    expect(h).toContain('<span class="pcount" data-pcount>Up to 3 pictures and 1 video</span><button type="button" class="btn quiet small" data-vcancel hidden>Cancel</button><button class="btn pri" type="submit">Comment</button>');
  });
  it("counts the pictures and keeps at most 3, and 1 video", () => {
    expect(ZB.picCount(0, 0)).toBe("Up to 3 pictures and 1 video");
    expect(ZB.picCount(2, 0)).toBe("2 of 3 pictures");
    expect(ZB.picCount(1, 1)).toBe("1 of 3 pictures, 1 video");
    expect(ZB.picCount(0, 1)).toBe("1 video");
    expect(ZB.keepPics(["a", "b", "c", "d"], -1)).toEqual(["a", "b", "c"]);
    expect(ZB.keepPics(["a", "b", "c"], 1)).toEqual(["a", "c"]);
    const v = n => ({ name: n, type: "video/mp4" });
    expect(ZB.keepPics(["a", v("v1"), "b", v("v2"), "c", "d"], -1)).toEqual(["a", v("v1"), "b", "c"]);
  });
  it("a Helpful press flips the pill and its count at once (no reload)", () => {
    expect(ZB.helpfulNext(false, 2)).toEqual({ pressed: true, count: 3, text: " Helpful · 3", label: "Helpful, 3" });
    expect(ZB.helpfulNext(true, 3)).toEqual({ pressed: false, count: 2, text: " Helpful · 2", label: "Helpful, 2" });
    expect(ZB.helpfulNext(true, 0).count).toBe(0);
  });
  it("makes a video at most 1280 px on its long side, in even numbers", () => {
    expect(ZB.videoSize(1920, 1080)).toEqual([1280, 720]);
    expect(ZB.videoSize(1080, 1920)).toEqual([720, 1280]);
    expect(ZB.videoSize(640, 480)).toEqual([640, 480]);
    expect(ZB.videoSize(1001, 563)).toEqual([1000, 562]);
  });
  it("tells a video by its type or name, and which may go as they are", () => {
    expect(ZB.isVideoFile({ type: "video/quicktime", name: "IMG_1.MOV" })).toBe(true);
    expect(ZB.isVideoFile({ type: "", name: "clip.mp4" })).toBe(true);
    expect(ZB.isVideoFile({ type: "image/png", name: "a.png" })).toBe(false);
    expect(ZB.asIs({ type: "video/mp4", name: "a.mp4", size: 20e6 })).toBe(true);
    expect(ZB.asIs({ type: "video/mp4", name: "a.mp4", size: 30e6 })).toBe(false);
    expect(ZB.asIs({ type: "video/webm", name: "a.webm", size: 1e6 })).toBe(false);
  });
});

describe("Helpful", () => {
  it("counts once a person, toggles off, and not on your own comment", async () => {
    const [a, pa] = await signedIn("author"); const [b] = await signedIn("reader");
    const id = await request({ status: "accepted" });
    await comment(id, a, "Holding SELECT fixes it.");
    const cid = (await one("SELECT id FROM comments")).id;
    await call(`/board/comment/${cid}/helpful`, { method: "POST", cookie: b });
    expect(await page(id, b)).toMatch(/<button class="hp" aria-pressed="true" aria-label="Helpful, 1">.*Helpful · 1<\/button>/);
    await call(`/board/comment/${cid}/helpful`, { method: "POST", cookie: a });
    expect((await one("SELECT COUNT(*) AS n FROM comment_votes")).n).toBe(1);
    await call(`/board/comment/${cid}/helpful`, { method: "POST", cookie: b });
    expect((await one("SELECT COUNT(*) AS n FROM comment_votes")).n).toBe(0);
  });
  it("a comment with 3 counted votes is marked Most helpful; young accounts do not count", async () => {
    const [a] = await signedIn("author");
    const id = await request({ status: "accepted" });
    await comment(id, a, "The fix.");
    const cid = (await one("SELECT id FROM comments")).id;
    for (const n of ["r1", "r2"]) await call(`/board/comment/${cid}/helpful`, { method: "POST", cookie: (await signedIn(n))[0] });
    const [y] = await signedIn("young", { young: true, discordCreatedAt: Date.now() - 86400000 });
    await call(`/board/comment/${cid}/helpful`, { method: "POST", cookie: y });
    expect(await page(id)).not.toContain("Most helpful");
    await call(`/board/comment/${cid}/helpful`, { method: "POST", cookie: (await signedIn("r3"))[0] });
    expect(await page(id)).toContain("Most helpful");
  });
});

describe("pictures in comments", () => {
  it("up to 3, cleaned, shown with the comment", async () => {
    const [a] = await signedIn("author");
    const id = await request({ status: "accepted" });
    const r = await comment(id, a, "Like this:", [pic(jpeg()), pic(png(), "b.png", "image/png"), pic(jpeg()), pic(jpeg())]);
    expect(r.status).toBe(303);
    const rows = (await env.DB.prepare("SELECT key, comment_id, type FROM media ORDER BY slot").all()).results;
    expect(rows.length).toBe(3);
    expect(rows.every(x => x.comment_id)).toBe(true);
    const h = await page(id);
    for (const x of rows) expect(h).toContain(`/board/media/${x.key}`);
    const got = new Uint8Array(await (await call(`/board/media/${rows[0].key}`)).arrayBuffer());
    expect(new TextDecoder("latin1").decode(got)).not.toContain("GPS-21.5S");
  });
  it("refuses a file that is not a picture, and keeps no comment for it", async () => {
    const [a] = await signedIn("author");
    const id = await request({ status: "accepted" });
    const r = await comment(id, a, "See this", [pic(new Uint8Array([1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16]), "x.jpg")]);
    expect(r.status).toBe(400);
    expect((await one("SELECT COUNT(*) AS n FROM comments")).n).toBe(0);
  });
  it("a hidden comment's pictures are not served", async () => {
    const [a] = await signedIn("author");
    const id = await request({ status: "accepted" });
    await comment(id, a, "Pic", [pic(jpeg())]);
    await env.DB.prepare("UPDATE comments SET hidden = 1").run();
    const key = (await one("SELECT key FROM media")).key;
    expect((await call(`/board/media/${key}`)).status).toBe(404);
  });
});
