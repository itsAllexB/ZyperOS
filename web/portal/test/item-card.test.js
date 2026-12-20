// Each public item's link picture: drawn once from its kind, title, step,
// votes and handheld, kept in storage, and named by its state
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, request } from "./helpers.js";

beforeEach(wipe);
const PNG = [0x89, 0x50, 0x4e, 0x47];

describe("item link cards", () => {
  it("draw a PNG for a public item, and keep it", async () => {
    const id = await request({ status: "accepted", kind: "idea", title: "Stream the handheld's screen to a computer or phone, over USB or Wi-Fi" });
    const r = await call(`/board/${id}/card.png`);
    expect(r.status).toBe(200);
    expect(r.headers.get("content-type")).toBe("image/png");
    const b = new Uint8Array(await r.arrayBuffer());
    expect([...b.slice(0, 4)]).toEqual(PNG);
    expect(b.length).toBeGreaterThan(5000);
    expect(await env.MEDIA.head(`cards/${id}.png`)).not.toBeNull();
  });
  it("are the item page's link picture, named by its state", async () => {
    const id = await request({ status: "accepted", title: "Rewind in games" });
    const h = await (await call(`/board/${id}`)).text();
    const m = h.match(new RegExp(`<meta property="og:image" content="https://zyperos\\.com/board/${id}/card\\.png\\?v=([0-9a-f]{10})">`));
    expect(m).not.toBeNull();
    await env.DB.prepare("UPDATE requests SET title = 'Rewind in every game' WHERE id = ?").bind(id).run();
    const h2 = await (await call(`/board/${id}`)).text();
    expect(h2).not.toContain(`card.png?v=${m[1]}`);
  });
  it("are not drawn for an item that is not public", async () => {
    const id = await request({ status: "new" });
    expect((await call(`/board/${id}/card.png`)).status).toBe(404);
  });
});

describe("a card after its item leaves the board", () => {
  it("is not served, and its kept copy goes", async () => {
    const id = await request({ status: "accepted", title: "Something to hide" });
    expect((await call(`/board/${id}/card.png`)).status).toBe(200);
    expect(await env.MEDIA.head(`cards/${id}.png`)).not.toBeNull();
    await env.DB.prepare("UPDATE requests SET status = 'hidden' WHERE id = ?").bind(id).run();
    expect((await call(`/board/${id}/card.png`)).status).toBe(404);
    expect(await env.MEDIA.head(`cards/${id}.png`)).toBeNull();
  });
  it("is kept by browsers for an hour at most", async () => {
    const id = await request({ status: "accepted" });
    expect((await call(`/board/${id}/card.png`)).headers.get("cache-control")).toBe("public, max-age=3600");
  });
});
