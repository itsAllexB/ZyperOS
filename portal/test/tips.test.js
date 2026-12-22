// Tips: Stripe's webhook, the thank-you page that only the payer's browser
// opens, the site's list, the Discord role, and the owner's page.
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call as raw, signedIn } from "./helpers.js";
import { sha256 } from "../src/auth/session.js";
import { putSetting } from "../src/db.js";

const SECRET = "whsec_test";
const E = { STRIPE_WEBHOOK_SECRET: SECRET, REPO: "tarikbc/ZyperOS", DISCORD_GUILD_ID: "G", DISCORD_TOKEN: "b" };
const call = (path, o = {}) => raw(path, { ...o, envOver: { ...E, ...o.envOver } });
const T = "/tips/thanks", ROLE = "/board/tips/role";
let given, taken, member;
beforeEach(async () => {
  await wipe(); given = []; taken = []; member = true;
  await putSetting(env.DB, "discord_treat", JSON.stringify("TREAT"));
  vi.spyOn(globalThis, "fetch").mockImplementation(async (url, init = {}) => {
    if (init.method === "PUT") { if (member === "down") return new Response(null, { status: 500 });
      if (!member) return Response.json({ code: 10007 }, { status: 404 });
      given.push(String(url)); return new Response(null, { status: 204 }); }
    if (init.method === "DELETE") { taken.push(String(url)); return new Response(null, { status: 204 }); }
    return Response.json({ roles: ["TREAT"] });
  });
});
afterEach(() => vi.restoreAllMocks());

const sign = async (body, t, secret = SECRET) => {
  const k = await crypto.subtle.importKey("raw", new TextEncoder().encode(secret), { name: "HMAC", hash: "SHA-256" }, false, ["sign"]);
  return [...new Uint8Array(await crypto.subtle.sign("HMAC", k, new TextEncoder().encode(`${t}.${body}`)))].map(b => b.toString(16).padStart(2, "0")).join("");
};
async function stripe(type, object, { secret, age = 0, header } = {}) {
  const body = JSON.stringify({ type, data: { object } }), t = Math.floor(Date.now() / 1000) - age;
  return call("/board/hooks/stripe", { method: "POST", body, headers: { Origin: "https://stripe.example", "Stripe-Signature": header ?? `t=${t},v1=${await sign(body, t, secret)}` } });
}
const session = (o = {}) => ({ id: "cs_1", mode: "payment", payment_status: "paid", payment_intent: "pi_1", amount_total: 1000, currency: "usd", metadata: { project: "zyperos-tip" }, ...o });
const paid = (o, how) => stripe("checkout.session.completed", session(o), how);
const rows = async () => (await env.DB.prepare("SELECT * FROM tips ORDER BY id").all()).results;
// A browser that opened Stripe from the tip page: its cookie and what went with the payment
async function browser() {
  const r = await call("/board/tips/start", { method: "POST" });
  return { set: r.headers.get("set-cookie"), cookie: r.headers.get("set-cookie").split(";")[0], ref: (await r.json()).ref };
}
const discordPerson = async (name = "sami") => { const [c, id] = await signedIn(name); await env.DB.prepare("INSERT INTO identities (provider, provider_id, person_id) VALUES ('discord', ?, ?)").bind("D" + id, id).run(); return [c, id]; };
const show = (n, o = {}) => env.DB.prepare("INSERT INTO tips (amount, currency, paid_at, name, words, state, day_known) VALUES (?, ?, ?, ?, ?, ?, ?)").bind(o.amount || 500, o.currency || "usd", Date.UTC(2026, 11, n), o.name || "P" + n, o.words || null, o.state || "shown", o.day ?? 1).run();

describe("Stripe's webhook", () => {
  it("keeps a paid tip, once, with no name or email", async () => {
    const o = { customer_details: { name: "Real Name", email: "a@b.c" } };
    expect((await paid(o)).status).toBe(200);
    await paid(o);
    const r = await rows();
    expect(r).toHaveLength(1);
    expect(r[0]).toMatchObject({ amount: 1000, currency: "usd", monthly: 0, state: "private", name: null });
    expect(JSON.stringify(r)).not.toMatch(/Real Name|a@b\.c/);
  });
  it("refuses a wrong, old or missing signature, and everything with no secret set", async () => {
    expect((await paid({}, { secret: "other" })).status).toBe(401);
    expect((await paid({}, { age: 900 })).status).toBe(401);
    expect((await paid({}, { header: "" })).status).toBe(401);
    expect((await call("/board/hooks/stripe", { method: "POST", body: "{}", envOver: { STRIPE_WEBHOOK_SECRET: "" } })).status).toBe(401);
    expect(await rows()).toHaveLength(0);
  });
  it("passes over the account's other payments, and one not paid yet", async () => {
    await paid({ metadata: {} });
    await paid({ metadata: { project: "another" } });
    await paid({ payment_status: "unpaid" });
    expect(await rows()).toHaveLength(0);
    // Pix, paid a moment later
    await stripe("checkout.session.async_payment_succeeded", session({ currency: "brl" }));
    expect((await rows())[0].currency).toBe("brl");
  });
  it("knows a monthly tip, and takes a refunded or disputed one off the list", async () => {
    await paid({ mode: "subscription", payment_intent: null });
    expect((await rows())[0].monthly).toBe(1);
    for (let n = 1; n <= 5; n++) await show(n);
    await env.DB.prepare("UPDATE tips SET payment_id = 'pi_' || name WHERE name IS NOT NULL").run();
    await stripe("charge.refunded", { payment_intent: "pi_P5", refunded: false });
    expect((await (await call("/board/tips/latest.json")).json()).tips).toHaveLength(5);
    await stripe("charge.refunded", { payment_intent: "pi_P5", refunded: true });
    expect((await (await call("/board/tips/latest.json")).json()).tips.map(t => t.name)).toEqual(["P4", "P3", "P2", "P1"]);
    await stripe("charge.dispute.created", { payment_intent: "pi_P4" });
    expect((await (await call("/board/tips/latest.json")).json()).tips).toEqual([]);
  });
});

it("a refunded monthly tip is known by its customer, and no one-time tip goes with it", async () => {
  await paid({ id: "cs_m", mode: "subscription", payment_intent: null, customer: "cus_1" });
  await paid({ id: "cs_o", customer: "cus_1" });
  await paid({ id: "cs_n", mode: "subscription", payment_intent: null, customer: null });
  await stripe("charge.refunded", { payment_intent: "pi_later", customer: "cus_1", refunded: true });
  expect((await rows()).map(r => !!r.refunded_at)).toEqual([true, false, false]);
  await stripe("charge.refunded", { payment_intent: null, customer: null, refunded: true });
  expect((await rows()).map(r => !!r.refunded_at)).toEqual([true, false, false]);
});

describe("the thank-you page is the payer's alone", () => {
  it("puts the secret in a cookie no script reads, and sends out only its fingerprint", async () => {
    const b = await browser();
    expect(b.set).toMatch(/^zb_tip=[\w-]{43}; Path=\/; HttpOnly; Secure; SameSite=Lax; Max-Age=172800$/);
    expect(b.ref).toBe(await sha256(b.cookie.slice(7)));
    expect((await call("/board/tips/start", { method: "POST", headers: { Origin: "https://evil.example" } })).status).toBe(403);
  });
  it("keeps a browser's secret when it opens Stripe again", async () => {
    const b = await browser(), again = await call("/board/tips/start", { method: "POST", cookie: b.cookie });
    expect((await again.json()).ref).toBe(b.ref);
    expect(again.headers.get("set-cookie")).toContain(b.cookie);
  });
  it("shows the form in the browser that paid, and nothing in any other", async () => {
    const b = await browser(), other = await browser();
    await paid({ client_reference_id: b.ref });
    const mine = await call(T, { cookie: b.cookie }), t = await mine.text();
    expect(t).toContain("$10");
    expect(t).toContain('name="role"');
    expect(mine.headers.get("cache-control")).toBe("no-store");
    expect(mine.headers.get("x-robots-tag")).toContain("noindex");
    // The same address elsewhere: no cookie, another tip's cookie, the
    // fingerprint in place of the secret, Stripe's own ids in the address
    for (const [path, cookie] of [[T, undefined], [T, other.cookie], [T, "zb_tip=" + b.ref], [T, "zb_tip=" + b.ref.slice(0, 43)], [T + "?s=cs_1&ref=" + b.ref, undefined]]) {
      const x = await (await call(path, { cookie })).text();
      expect(x).not.toContain("$10");
      expect(x).not.toContain('name="role"');
    }
  });
  it("takes no answer and gives no role to a browser that did not pay", async () => {
    const b = await browser(), other = await browser(), [c] = await discordPerson();
    await paid({ client_reference_id: b.ref });
    for (const cookie of [c, `${c}; ${other.cookie}`]) {
      await call(T, { method: "POST", form: { name: "Thief", show: "1", role: "1" }, cookie });
      expect((await call(ROLE, { cookie })).headers.get("location")).toBe(T);
    }
    expect((await rows())[0]).toMatchObject({ answered_at: null, name: null, person_id: null });
    expect(given).toEqual([]);
  });
  it("is answered once, and closes after two days and at a refund", async () => {
    const b = await browser();
    await paid({ client_reference_id: b.ref });
    await call(T, { method: "POST", form: { name: "Ana", show: "1" }, cookie: b.cookie });
    await call(T, { method: "POST", form: { name: "Bob", show: "1", role: "1" }, cookie: b.cookie });
    expect((await rows())[0]).toMatchObject({ name: "Ana", state: "asked", want_role: 0 });
    const r = await call(T, { cookie: b.cookie });
    expect(r.headers.get("set-cookie")).toContain("zb_tip=; Path=/; HttpOnly; Secure; SameSite=Lax; Max-Age=0");
    await env.DB.prepare("UPDATE tips SET answered_at = NULL, paid_at = paid_at - 172800001").run();
    expect(await (await call(T, { cookie: b.cookie })).text()).not.toContain("<form class=\"tipform\"");
    await env.DB.prepare("UPDATE tips SET paid_at = paid_at + 172800001, refunded_at = 1").run();
    expect(await (await call(T, { cookie: b.cookie })).text()).not.toContain("<form class=\"tipform\"");
  });
  it("has an address of its own, without the Board's bar, and comes back to it after a language pick", async () => {
    const x = await (await call(T)).text();
    expect(x).not.toContain('class="bbar"');
    expect(x).not.toContain('data-site-link="Board" aria-current');
    expect(await (await call("/board")).text()).toContain('data-site-link="Board" aria-current');
    expect(x).toContain(`name="return" value="${T}"`);
    const l = await call("/board/lang", { method: "POST", form: { l: "fr", return: T } });
    expect(l.headers.get("location")).toBe(T);
    for (const bad of ["/tips/thanks/../../x", "/tips/thanksx", "/tips//evil.example", "//evil.example"])
      expect((await call("/board/lang", { method: "POST", form: { l: "fr", return: bad } })).headers.get("location")).toBe("/board");
  });
  it("waits for Stripe's message, then stops asking", async () => {
    const b = await browser();
    expect((await call(T, { cookie: b.cookie })).headers.get("refresh")).toBe(`2; url=${T}?n=1`);
    expect((await call(T + "?n=8", { cookie: b.cookie })).headers.get("refresh")).toBeNull();
  });
  it("stays private unless the person asks, with a name", async () => {
    for (const [i, form] of [{ name: "Ana", words: "Hi" }, {}].entries()) {
      const b = await browser();
      await paid({ id: "cs_p" + i, client_reference_id: b.ref });
      await call(T, { method: "POST", form, cookie: b.cookie });
    }
    for (const r of await rows()) expect(r).toMatchObject({ state: "private", name: null, words: null });
  });
});

it("asks for a name when there is none to show, and keeps what was typed", async () => {
  const b = await browser();
  await paid({ client_reference_id: b.ref });
  const t = await (await call(T, { method: "POST", form: { name: " ", words: 'Hi "you" <b>', show: "1", role: "1" }, cookie: b.cookie })).text();
  expect(t).toContain("Write a name to show your tip.");
  expect(t).toContain('value="Hi &quot;you&quot; &lt;b&gt;"');
  expect(t).toMatch(/id="ts"[^>]* checked>[^]*id="tr"[^>]* checked>/);
  expect((await rows())[0].answered_at).toBeNull();
});

describe("the role", () => {
  const ask = async () => { const b = await browser(); await paid({ client_reference_id: b.ref }); await call(T, { method: "POST", form: { role: "1" }, cookie: b.cookie }); return b; };
  it("asks for Discord first, then gives the role to one account only", async () => {
    const b = await ask();
    expect((await call(ROLE, { cookie: b.cookie })).headers.get("location")).toBe("/board/signin/discord?return=%2Fboard%2Ftips%2Frole");
    const [c, id] = await discordPerson(), [c2] = await discordPerson("second");
    expect(await (await call(ROLE, { cookie: `${c}; ${b.cookie}` })).text()).toContain("Treat Giver");
    expect(given).toEqual([`https://discord.com/api/v10/guilds/G/members/D${id}/roles/TREAT`]);
    expect((await call(ROLE, { cookie: `${c2}; ${b.cookie}` })).headers.get("location")).toBe(T);
    expect(given).toHaveLength(1);
  });
  it("links Discord to someone signed in another way", async () => {
    const b = await ask(), [c] = await signedIn("gh", { github: "gh" });
    expect((await call(ROLE, { cookie: `${c}; ${b.cookie}` })).headers.get("location")).toContain("&link=1");
  });
  it("can be tried again after joining the server", async () => {
    const b = await ask(), [c] = await discordPerson();
    member = false;
    expect(await (await call(ROLE, { cookie: `${c}; ${b.cookie}` })).text()).toContain("Join our Discord");
    expect((await rows())[0].person_id).toBeNull();
    member = true;
    await call(ROLE, { cookie: `${c}; ${b.cookie}` });
    expect(given).toHaveLength(1);
  });
});

describe("the role is made by the owner, and offered from then on", () => {
  it("makes that one role and no rank, once", async () => {
    await env.DB.prepare("DELETE FROM settings WHERE key = 'discord_treat'").run();
    const b = await browser(); await paid({ client_reference_id: b.ref });
    expect(await (await call(T, { cookie: b.cookie })).text()).not.toContain('name="role"');
    let made = [];
    globalThis.fetch.mockImplementation(async (url, init = {}) => {
      if (init.method === "POST") { const r = { id: "NEW", ...JSON.parse(init.body) }; made.push(r); return Response.json(r); }
      return Response.json([{ id: "G", name: "@everyone" }, ...made]);
    });
    const [other] = await signedIn("dev", { github: "dev", maint: true }), [owner] = await signedIn("tarikbc", { github: "tarikbc", maint: true });
    expect((await call("/board/inbox/tips/role", { method: "POST", cookie: other })).status).toBe(404);
    expect(made).toEqual([]);
    expect(await (await call("/board/inbox/tips", { cookie: owner })).text()).toContain("Make the role");
    for (let i = 0; i < 2; i++) await call("/board/inbox/tips/role", { method: "POST", cookie: owner });
    expect(made.map(r => [r.name, r.permissions])).toEqual([["Treat Giver", "0"]]);
    expect(await env.DB.prepare("SELECT 1 FROM settings WHERE key = 'discord_roles'").first()).toBeNull();
    expect(await (await call(T, { cookie: b.cookie })).text()).toContain('name="role"');
  });
});

describe("the role's edges", () => {
  const ask = async () => { const b = await browser(); await paid({ client_reference_id: b.ref }); await call(T, { method: "POST", form: { role: "1" }, cookie: b.cookie }); return b; };
  it("keeps the claim when Discord does not answer, so no second account takes it", async () => {
    const b = await ask(), [c, id] = await discordPerson(), [c2] = await discordPerson("second");
    member = "down";
    expect(await (await call(ROLE, { cookie: `${c}; ${b.cookie}` })).text()).toContain("Discord did not answer");
    expect((await rows())[0]).toMatchObject({ person_id: id, granted_at: null });
    member = true;
    expect((await call(ROLE, { cookie: `${c2}; ${b.cookie}` })).headers.get("location")).toBe(T);
    expect(given).toEqual([]);
    await call(ROLE, { cookie: `${c}; ${b.cookie}` });
    expect(given).toHaveLength(1);
    // Given once: opening the page again asks Discord nothing, whatever it says now
    member = false;
    expect(await (await call(ROLE, { cookie: `${c}; ${b.cookie}` })).text()).toContain("Treat Giver");
    expect((await rows())[0].person_id).toBe(id);
  });
  it("gives a blocked account nothing", async () => {
    const b = await ask(), [c, id] = await discordPerson();
    await env.DB.prepare("UPDATE people SET blocked = 1 WHERE id = ?").bind(id).run();
    await call(ROLE, { cookie: `${c}; ${b.cookie}` });
    expect(given).toEqual([]);
    expect((await rows())[0].person_id).toBeNull();
  });
});

describe("the site's list", () => {
  it("appears at four, newest first, ten at most, and never with a private one", async () => {
    const get = async () => (await (await call("/board/tips/latest.json")).json()).tips;
    for (let n = 1; n <= 3; n++) await show(n);
    await show(20, { state: "asked", name: "Not yet" });
    await show(21, { state: "private", name: "Never" });
    expect(await get()).toEqual([]);
    await show(5, { currency: "brl", amount: 5000, words: "Valeu!", day: 0 });
    expect((await get())[0]).toEqual({ name: "P5", words: "Valeu!", amount: 50, currency: "BRL", monthly: false, day: null });
    for (let n = 6; n <= 14; n++) await show(n);
    const l = await get();
    expect(l).toHaveLength(10);
    expect(l[0]).toMatchObject({ name: "P14", day: "2026-12-14" });
  });
});

describe("the site's list, kept for a minute", () => {
  const envOver = { PAGE_CACHE_SECONDS: "60" }, get = () => call("/board/tips/latest.json", { envOver });
  it("answers the next visitor with no database, and drops the copy when I hide or add one", async () => {
    await caches.default.delete(new Request(`${env.ORIGIN || "https://zyperos.com"}/board/tips/latest.json`));
    for (let n = 1; n <= 5; n++) await show(n);
    const a = await get();
    expect(a.headers.get("x-board-cache")).toBe(null);
    expect((await a.json()).tips).toHaveLength(5);
    await show(6);
    const b = await get();
    expect(b.headers.get("x-board-cache")).toBe("hit");
    expect(b.headers.get("cache-control")).toBe("public, max-age=60");
    expect((await b.json()).tips).toHaveLength(5);
    const [me] = await signedIn("tarik", { github: "tarikbc", maint: true });
    await call(`/board/inbox/tips/${(await rows())[0].id}`, { method: "POST", form: { to: "hidden" }, cookie: me, envOver });
    expect((await (await get()).json()).tips.map(t => t.name)).toEqual(["P6", "P5", "P4", "P3", "P2"]);
    await call("/board/inbox/tips", { method: "POST", form: { name: "New", amount: "5", currency: "USD", day: "2026-12-20", agreed: "1" }, cookie: me, envOver });
    expect((await (await get()).json()).tips[0].name).toBe("New");
  });
  it("a deleted account's name leaves the kept list at once", async () => {
    await caches.default.delete(new Request(`${env.ORIGIN || "https://zyperos.com"}/board/tips/latest.json`));
    for (let n = 1; n <= 5; n++) await show(n);
    const [c, id] = await signedIn("sami");
    await env.DB.prepare("UPDATE tips SET person_id = ? WHERE name = 'P5'").bind(id?.id ?? id).run();
    expect((await (await get()).json()).tips.map(t => t.name)).toContain("P5");
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM tips WHERE person_id IS NOT NULL").first()).n).toBe(1);
    await call("/board/me/delete", { method: "POST", cookie: c, envOver });
    expect((await (await get()).json()).tips.map(t => t.name)).toEqual(["P4", "P3", "P2", "P1"]);
  });
});

describe("the owner's page", () => {
  it("is his alone: not another maintainer's, not a visitor's", async () => {
    await show(1, { state: "asked", name: "Ana" });
    const [me] = await signedIn("tarik", { github: "tarikbc", maint: true }), [maint] = await signedIn("m", { github: "other", maint: true }), [fake] = await signedIn("x", { github: "tarikbc2" });
    const id = (await rows())[0].id;
    for (const cookie of [undefined, maint, fake]) {
      expect((await call("/board/inbox/tips", { cookie })).status).toBe(404);
      expect((await call(`/board/inbox/tips/${id}`, { method: "POST", form: { to: "shown" }, cookie })).status).toBe(404);
      expect((await call("/board/inbox/tips", { method: "POST", form: { name: "x", amount: "5", currency: "USD", agreed: "1" }, cookie })).status).toBe(404);
    }
    expect(await (await call("/board/inbox/tips", { cookie: me })).text()).toContain("Ana");
    await call(`/board/inbox/tips/${id}`, { method: "POST", form: { to: "shown" }, cookie: me });
    expect((await rows())[0].state).toBe("shown");
  });
  it("never shows a private tip, and writes names as text", async () => {
    await show(1, { state: "private", name: null });
    const [me] = await signedIn("tarik", { github: "tarikbc", maint: true });
    await call(`/board/inbox/tips/${(await rows())[0].id}`, { method: "POST", form: { to: "shown" }, cookie: me });
    expect((await rows())[0].state).toBe("private");
    await call("/board/inbox/tips", { method: "POST", form: { name: "<img src=x>\u202e", amount: "20", currency: "BRL", agreed: "1" }, cookie: me });
    expect((await rows())[1]).toMatchObject({ name: "<img src=x>", amount: 2000, currency: "brl", day_known: 0 });
    expect(await (await call("/board/inbox/tips", { cookie: me })).text()).not.toContain("<img src=x>");
  });
});

it("a deleted account takes its name and words off its tip, and loses the role", async () => {
  const [c, id] = await discordPerson();
  await show(1, { name: "Ana", words: "Hi" });
  await env.DB.prepare("UPDATE tips SET person_id = ?").bind(id).run();
  await call("/board/me/delete", { method: "POST", cookie: c });
  expect((await rows())[0]).toMatchObject({ name: null, words: null, state: "private", person_id: null });
  expect(taken).toEqual([`https://discord.com/api/v10/guilds/G/members/D${id}/roles/TREAT`]);
});
