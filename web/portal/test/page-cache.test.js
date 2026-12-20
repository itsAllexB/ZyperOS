// Signed-out visitors' pages are kept for a moment; a signed-in person and
// one with a message to show always get a live page
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, request, signedIn } from "./helpers.js";
beforeEach(wipe);
const ON = { envOver: { PAGE_CACHE_SECONDS: "60" } };
let n = 0;
const fresh = () => `?f=open&t=${Date.now()}${++n}`;
describe("the page cache", () => {
  it("keeps a signed-out list for the next visitor, and tells the browser not to keep it", async () => {
    await request({ status: "accepted", title: "First one" });
    const q = fresh();
    const a = await call("/board" + q, ON);
    expect(await a.text()).toContain("First one");
    expect(a.headers.get("x-board-cache")).toBe(null);
    await request({ status: "accepted", title: "Second one" });
    const b = await call("/board" + q, ON);
    expect(b.headers.get("x-board-cache")).toBe("hit");
    expect(b.headers.get("cache-control")).toBe("no-cache");
    expect(await b.text()).not.toContain("Second one");
  });
  it("never serves a kept page to someone signed in, nor to one with a message", async () => {
    await request({ status: "accepted", title: "First one" });
    const q = fresh();
    await call("/board" + q, ON);
    await request({ status: "accepted", title: "Second one" });
    const [c] = await signedIn("sami");
    const live = await call("/board" + q, { ...ON, cookie: c });
    expect(live.headers.get("x-board-cache")).toBe(null);
    expect(await live.text()).toContain("Second one");
    const msg = await call("/board" + q, { ...ON, cookie: "zb_ok=saved" });
    expect(await msg.text()).toContain("Second one");
  });
  it("keeps only the list, items and the Pack, and nothing when it is off", async () => {
    const q = fresh();
    await call("/board/new" + q, ON);
    expect((await call("/board/new" + q, ON)).headers.get("x-board-cache")).toBe(null);
    const id = await request({ status: "accepted", title: "An item" });
    await call(`/board/${id}${q}`, ON);
    expect((await call(`/board/${id}${q}`, ON)).headers.get("x-board-cache")).toBe("hit");
    const q2 = fresh();
    await call("/board" + q2);
    expect((await call("/board" + q2)).headers.get("x-board-cache")).toBe(null);
  });
  it("a change anywhere makes every kept page stale at once: a hidden item is gone for visitors", async () => {
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const id = await request({ status: "accepted", title: "Spam to hide" });
    const q = fresh();
    expect(await (await call("/board" + q, ON)).text()).toContain("Spam to hide");
    expect(await (await call(`/board/${id}`, ON)).text()).toContain("Spam to hide");
    expect((await call(`/board/inbox/${id}/hide`, { ...ON, method: "POST", cookie: m })).status).toBe(303);
    const list = await call("/board" + q, ON);
    expect(list.headers.get("x-board-cache")).toBe(null);
    expect(await list.text()).not.toContain("Spam to hide");
    expect((await call(`/board/${id}`, ON)).status).toBe(404);
  });
  it("a refused change keeps the kept pages", async () => {
    const q = fresh();
    await call("/board" + q, ON);
    await call("/board/inbox/999/hide", { ...ON, method: "POST" });
    expect((await call("/board" + q, ON)).headers.get("x-board-cache")).toBe("hit");
  });
  it("a signed-out visitor's posts change nothing, so the kept pages stay", async () => {
    const id = await request({ status: "accepted", title: "An item" });
    const q = fresh();
    await call("/board" + q, ON);
    const vote = await call(`/board/${id}/vote`, { ...ON, method: "POST" });
    expect(vote.status).toBeLessThan(400);
    await call("/board/signin/email", { ...ON, method: "POST", form: { email: "someone@example.com" } });
    expect((await call("/board" + q, ON)).headers.get("x-board-cache")).toBe("hit");
    expect(await env.DB.prepare("SELECT value FROM settings WHERE key = 'page_v'").first()).toBe(null);
  });
});
