import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request, person, mailbox } from "./helpers.js";
import { notify } from "../src/notify.js";

let box, dms, dmFail;
beforeEach(async () => {
  await wipe();
  box = mailbox(); dms = []; dmFail = false;
  vi.spyOn(globalThis, "fetch").mockImplementation(async (url, init) => {
    const u = String(url);
    if (u === "https://discord.com/api/v10/users/@me/channels") {
      if (dmFail) return Response.json({ code: 50007, message: "Cannot send messages to this user" }, { status: 403 });
      return Response.json({ id: "dm" + JSON.parse(init.body).recipient_id });
    }
    const m = u.match(/^https:\/\/discord\.com\/api\/v10\/channels\/(\w+)\/messages$/);
    if (m) { dms.push({ channel: m[1], content: JSON.parse(init.body).content }); return Response.json({ id: "x" }); }
    throw new Error("unexpected fetch " + u);
  });
});
afterEach(() => vi.restoreAllMocks());

const E = () => ({ ...env, ORIGIN: "https://zyperos.com", EMAIL: box, DISCORD_TOKEN: "bot" });
async function run(fn) { const waits = []; await fn({ waitUntil: p => waits.push(p) }); await Promise.all(waits); }
const ident = (p, provider, id) => env.DB.prepare("INSERT INTO identities (provider, provider_id, person_id) VALUES (?, ?, ?)").bind(provider, id, p).run();

describe("delivery", () => {
  it("email people get an email with the link and a way to stop", async () => {
    const p = await person("dario", { email: "d@example.com" }); await ident(p, "email", "d@example.com");
    const id = await request({ title: "Black screen after sleep", status: "accepted" });
    await run(ctx => notify(E(), ctx, id, "Ready to test in 1.1.2-rc.4. Install it, then tell us if it works.", { to: p }));
    expect(box.sent).toHaveLength(1);
    expect(box.sent[0].to).toBe("d@example.com");
    expect(box.sent[0].subject).toBe(`#${id} Black screen after sleep: Ready to test in 1.1.2-rc.4`);
    expect(box.sent[0].text).toContain(`https://zyperos.com/board/${id}`);
    expect(box.sent[0].text).toContain("https://zyperos.com/board/me");
    expect(dms).toHaveLength(0);
  });
  it("with email off (SEND_EMAIL), no email goes: the update stays on the bell", async () => {
    const p = await person("dario", { email: "d@example.com" }); await ident(p, "email", "d@example.com");
    const id = await request({ title: "Black screen after sleep", status: "accepted" });
    await run(ctx => notify({ ...E(), SEND_EMAIL: "" }, ctx, id, "Ready to test in 1.1.2-rc.4.", { to: p }));
    expect(box.sent).toHaveLength(0);
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM updates WHERE person_id = ?").bind(p).first()).n).toBe(1);
  });
  it("Discord people get a message from Zyper", async () => {
    const p = await person("sami"); await ident(p, "discord", "123");
    const id = await request({ status: "accepted" });
    await run(ctx => notify(E(), ctx, id, "Accepted. Your request is on the board now.", { to: p }));
    expect(dms).toEqual([{ channel: "dm123", content: `Accepted. Your request is on the board now.\nhttps://zyperos.com/board/${id}` }]);
    expect(box.sent).toHaveLength(0);
  });
  it("a GitHub person with no email, and people with messages off, get the bell only", async () => {
    const g = await person("kai"); await ident(g, "github", "42");
    const off = await person("quiet", { email: "q@example.com" }); await ident(off, "email", "q@example.com");
    await env.DB.prepare("UPDATE people SET notify = 0 WHERE id = ?").bind(off).run();
    const id = await request({ status: "accepted" });
    await run(ctx => notify(E(), ctx, id, "Released in 1.1.2.", { to: [g, off] }));
    expect(box.sent).toHaveLength(0);
    expect(dms).toHaveLength(0);
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM updates").first()).n).toBe(2);
  });
  it("a Discord message that cannot go stays on the site, once", async () => {
    const p = await person("sami"); await ident(p, "discord", "123");
    const id = await request({ status: "accepted" });
    dmFail = true;
    await run(ctx => notify(E(), ctx, id, "Accepted.", { to: p }));
    await run(ctx => notify(E(), ctx, id, "Second.", { to: p }));
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM updates WHERE sent = 1").first()).n).toBe(2);
    const calls = globalThis.fetch.mock.calls.filter(c => String(c[0]).includes("/users/@me/channels"));
    expect(calls).toHaveLength(2);
  });
  it("the person who did it is not told", async () => {
    const p = await person("kai", { email: "k@example.com" }); await ident(p, "email", "k@example.com");
    const id = await request({ status: "accepted" });
    await env.DB.prepare("INSERT INTO follows (request_id, person_id) VALUES (?, ?)").bind(id, p).run();
    await run(ctx => notify(E(), ctx, id, "kai is working on it.", { to: "followers", actor: p }));
    expect(box.sent).toHaveLength(0);
  });
});

describe("the bell", () => {
  it("counts unseen updates, lists them, and clears the count", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ title: "Sync saves", status: "accepted" });
    await run(ctx => notify(E(), ctx, id, "Accepted. Your request is on the board now.", { to: p }));
    expect(await (await call("/board", { cookie: c })).text()).toMatch(/aria-label="Updates, 1 new"[\s\S]*?class="count-dot">1<\/b>/);
    const list = await (await call("/board/updates", { cookie: c })).text();
    expect(list).toContain("Accepted. Your request is on the board now.");
    expect(list).toContain(`href="/board/${id}"`);
    expect(await (await call("/board", { cookie: c })).text()).not.toContain('class="count-dot"');
  });
});
