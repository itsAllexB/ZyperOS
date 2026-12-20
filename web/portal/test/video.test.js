// Videos: MP4 only, 25 MB, one in a comment and one on the reporter's item;
// the phone's place and name are taken out; they play with Range requests.
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import worker from "../src/index.js";
import { wipe, signedIn, request } from "./helpers.js";
import { mp4, PLACE, jpeg } from "./fixtures.js";
import { checkVideo, scrubMp4 } from "../src/media.js";

beforeEach(wipe);
const E = { ...env, ORIGIN: "https://zyperos.com" };
const send = (path, cookie, field, files, extra = {}) => {
  const fd = new FormData(); for (const [k, v] of Object.entries(extra)) fd.append(k, v); for (const f of files) fd.append(field, f);
  return worker.fetch(new Request("https://zyperos.com" + path, { method: "POST", body: fd, headers: { Origin: "https://zyperos.com", Cookie: cookie } }), E, { waitUntil() {} });
};
const get = (path, headers = {}) => worker.fetch(new Request("https://zyperos.com" + path, { headers }), E, { waitUntil() {} });
const vid = (b = mp4(), name = "clip.mp4", type = "video/mp4") => new File([b], name, { type });
const text = b => new TextDecoder("latin1").decode(b);

describe("checking a video", () => {
  it("takes the phone's place and name out, and keeps every byte where it was", () => {
    const src = mp4(), out = scrubMp4(src);
    expect(out.length).toBe(src.length);
    expect(text(out)).not.toContain(PLACE);
    expect(text(out)).not.toContain("Pixel 8 Pro");
    expect(text(out)).not.toContain("com.apple.quicktime.location");
    expect(text(out)).toContain("free");
    expect(text(out.slice(out.length - 64))).toBe(text(src.slice(src.length - 64)));
  });
  it("refuses a file that is not an MP4, one without its index, and one over 25 MB", async () => {
    expect((await checkVideo(vid(jpeg(), "a.mp4"))).error).toBe("Videos can be MP4 or MOV.");
    expect((await checkVideo(vid(mp4({ moov: false })))).error).toBe("That video could not be read. Try another one.");
    expect((await checkVideo(vid(mp4({ data: 25 * 1024 * 1024 })))).error).toBe("Videos can be 25 MB at most.");
    const ok = await checkVideo(vid());
    expect(ok.type).toBe("video/mp4");
    expect(ok.ext).toBe("mp4");
  });
  it("refuses a video with a data track (a camera's GPS), and a track that does not say what it is", async () => {
    const gps = await checkVideo(vid(mp4({ tracks: ["vide", "soun", "meta"] })));
    expect(gps.error).toBe("This video has a data track the Board cannot check. Add it from the Board's page in a current browser: it makes the video smaller and leaves that track out.");
    expect((await checkVideo(vid(mp4({ tracks: ["vide", "gpmd"] })))).error).toMatch(/data track/);
    expect((await checkVideo(vid(mp4({ tracks: ["vide", null] })))).error).toMatch(/data track/);
    expect((await checkVideo(vid(mp4({ tracks: ["vide"] })))).type).toBe("video/mp4");
  });
  it("refuses a box that says it is longer than the file", () => {
    const b = mp4(); b[3] = 255; b[2] = 255;
    expect(scrubMp4(b)).toBe(null);
  });
});

describe("a video in a comment", () => {
  it("goes with the comment, beside pictures, and plays on the page", async () => {
    const [c] = await signedIn("tester");
    const id = await request({ status: "accepted" });
    expect((await send(`/board/${id}/comment`, c, "pics", [vid(), new File([jpeg()], "a.jpg", { type: "image/jpeg" })], { body: "Here it is." })).status).toBe(303);
    const rows = (await env.DB.prepare("SELECT key, type, kind FROM media ORDER BY slot").all()).results;
    expect(rows.map(r => r.type).sort()).toEqual(["image/jpeg", "video/mp4"]);
    const v = rows.find(r => r.type === "video/mp4");
    expect(text(new Uint8Array(await (await env.MEDIA.get(v.key)).arrayBuffer()))).not.toContain(PLACE);
    const h = await (await get(`/board/${id}`)).text();
    expect(h).toContain(`<video controls preload="metadata" playsinline src="/board/media/${v.key}"`);
  });
  it("takes one video a comment", async () => {
    const [c] = await signedIn("tester");
    const id = await request({ status: "accepted" });
    expect((await send(`/board/${id}/comment`, c, "pics", [vid(), vid()], { body: "Two." })).status).toBe(400);
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM comments").first()).n).toBe(0);
  });
});

describe("a video on the item", () => {
  it("the reporter adds one, beside the pictures; a second is refused", async () => {
    const [c, p] = await signedIn();
    const id = await request({ status: "accepted", person_id: p });
    expect((await send(`/board/${id}/media`, c, "file", [vid(mp4(), "IMG_1.MOV", "video/quicktime")])).status).toBe(303);
    expect((await send(`/board/${id}/media`, c, "file", [vid()])).status).toBe(400);
    const v = await env.DB.prepare("SELECT key, kind, type FROM media").first();
    expect(v.kind).toBe("video");
    expect(v.type).toBe("video/mp4");
    const h = await (await get(`/board/${id}`, { Cookie: c })).text();
    expect(h).toContain(`<video controls preload="metadata" playsinline src="/board/media/${v.key}"`);
    expect(h).toContain('accept="image/jpeg,image/png,image/webp,video/mp4,video/quicktime,video/webm"');
  });
});

describe("playing a video", () => {
  it("answers a range with 206, and the whole file with its length", async () => {
    const [c, p] = await signedIn();
    const id = await request({ status: "accepted", person_id: p });
    await send(`/board/${id}/media`, c, "file", [vid()]);
    const { key, size } = await env.DB.prepare("SELECT key, size FROM media").first();
    const whole = await get("/board/media/" + key);
    expect(whole.status).toBe(200);
    expect(whole.headers.get("accept-ranges")).toBe("bytes");
    expect(whole.headers.get("content-type")).toBe("video/mp4");
    expect((await whole.arrayBuffer()).byteLength).toBe(size);
    const part = await get("/board/media/" + key, { Range: "bytes=0-7" });
    expect(part.status).toBe(206);
    expect(part.headers.get("content-range")).toBe(`bytes 0-7/${size}`);
    expect((await part.arrayBuffer()).byteLength).toBe(8);
    const tail = await get("/board/media/" + key, { Range: "bytes=-4" });
    expect(tail.status).toBe(206);
    expect(tail.headers.get("content-range")).toBe(`bytes ${size - 4}-${size - 1}/${size}`);
    expect((await get("/board/media/" + key, { Range: `bytes=${size + 5}-` })).status).toBe(416);
    // A range that ends before it starts is not a range: the whole file
    expect((await get("/board/media/" + key, { Range: "bytes=5-3" })).status).toBe(200);
  });
});

describe("the compression library", () => {
  it("is served as JavaScript from /board/vendor", async () => {
    const r = await get("/board/vendor/video.mjs");
    expect(r.status).toBe(200);
    expect(r.headers.get("content-type")).toMatch(/javascript/);
    expect((await get("/board/vendor/MEDIABUNNY-LICENSE.txt")).status).toBe(200);
  });
});
