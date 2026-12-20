import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, sessionOf, mailbox } from "./helpers.js";

let box, turnstile;
beforeEach(async () => {
  await wipe();
  box = mailbox();
  turnstile = true;
  vi.spyOn(globalThis, "fetch").mockImplementation(async (url) => {
    if (String(url).includes("challenges.cloudflare.com/turnstile")) return Response.json({ success: turnstile });
    throw new Error("unexpected fetch " + url);
  });
});
afterEach(() => vi.restoreAllMocks());

let nonce = null;
const ask = async (email = "Dario@Example.com", ret = "/board/new") => {
  const r = await call("/board/signin/email", { method: "POST", form: { email, "cf-turnstile-response": "tok", return: ret }, envOver: { EMAIL: box } });
  const m = (r.headers.get("set-cookie") || "").match(/zb_e=[^;]+/);
  if (m) nonce = m[0];
  return r;
};
const open = path => call(path, { cookie: nonce });
const linkIn = m => m.text.match(/https:\/\/zyperos\.com(\/board\/signin\/email\/[\w-]+\?return=[^\s]*)/)[1];
const codeIn = m => m.text.match(/\b(\d{6})\b/)[1];

describe("asking for a link", () => {
  it("sends one email with a link and a 6-digit code", async () => {
    const r = await ask();
    expect(r.status).toBe(200);
    expect(await r.text()).toContain("Check your email");
    expect(box.sent).toHaveLength(1);
    const m = box.sent[0];
    expect(m.to).toBe("dario@example.com");
    expect(m.subject).toBe("Sign in to the ZyperOS Board");
    expect(m.from).toEqual({ email: "board@zyperos.com", name: "ZyperOS Board" });
    expect(linkIn(m)).toMatch(/^\/board\/signin\/email\//);
    expect(codeIn(m)).toMatch(/^\d{6}$/);
  });
  it("sends nothing more within a minute, and says the same", async () => {
    await ask();
    const r = await ask();
    expect(await r.text()).toContain("Check your email");
    expect(box.sent).toHaveLength(1);
  });
  it("refuses when Turnstile says no", async () => {
    turnstile = false;
    const r = await ask();
    expect(r.status).toBe(400);
    expect(await r.text()).toContain("The human check did not finish. Send again.");
    expect(box.sent).toHaveLength(0);
  });
  it("refuses an address that is not one", async () => {
    const r = await ask("not-an-email");
    expect(r.status).toBe(400);
    expect(box.sent).toHaveLength(0);
  });
});

describe("the link", () => {
  it("signs a new person in and asks for a name, prefilled", async () => {
    await ask("dario.r+x@example.com");
    const r = await open(linkIn(box.sent[0]));
    expect(r.status).toBe(303);
    expect(r.headers.get("location")).toBe("/board/signin/name?return=%2Fboard%2Fnew");
    const s = sessionOf(r);
    expect(s).toBeTruthy();
    const page = await (await call("/board/signin/name?return=%2Fboard%2Fnew", { cookie: s })).text();
    expect(page).toContain('value="dariorx"');
    const done = await call("/board/signin/name", { method: "POST", cookie: s, form: { name: "  Dario  R ", return: "/board/new" } });
    expect(done.headers.get("location")).toBe("/board/new");
    const p = await env.DB.prepare("SELECT name, email FROM people").first();
    expect(p).toEqual({ name: "Dario R", email: "dario.r+x@example.com" });
  });
  it("signs a known person straight in", async () => {
    await ask();
    await open(linkIn(box.sent[0]));
    await env.DB.prepare("DELETE FROM login_links").run();
    await ask();
    const r = await open(linkIn(box.sent[1]));
    expect(r.headers.get("location")).toBe("/board/new");
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM people").first()).n).toBe(1);
  });
  it("works once", async () => {
    await ask();
    await open(linkIn(box.sent[0]));
    const r = await open(linkIn(box.sent[0]));
    expect(r.status).toBe(400);
    expect(await r.text()).toContain("This link was used. Ask for a new one.");
  });
  it("is too old after 15 minutes", async () => {
    await ask();
    await env.DB.prepare("UPDATE login_links SET expires_at = ?").bind(Date.now() - 1).run();
    const r = await open(linkIn(box.sent[0]));
    expect(await r.text()).toContain("This link is too old");
  });
  it("never sends anyone off the Board", async () => {
    await ask("a@example.com", "https://evil.example/");
    const r = await open(linkIn(box.sent[0]));
    expect(r.headers.get("location")).toMatch(/^\/board/);
  });
});

describe("the code, for a link opened on another device", () => {
  it("signs the waiting browser in once", async () => {
    await ask();
    const code = codeIn(box.sent[0]);
    const r = await call("/board/signin/code", { method: "POST", form: { email: "dario@example.com", code, return: "/board/new" } });
    expect(r.status).toBe(303);
    expect(sessionOf(r)).toBeTruthy();
    const again = await call("/board/signin/code", { method: "POST", form: { email: "dario@example.com", code, return: "/board/new" } });
    expect(again.status).toBe(400);
  });
  it("stops taking guesses after 5 wrong codes", async () => {
    await ask();
    const code = codeIn(box.sent[0]);
    const wrong = code === "000000" ? "111111" : "000000";
    for (let i = 0; i < 5; i++) await call("/board/signin/code", { method: "POST", form: { email: "dario@example.com", code: wrong } });
    const r = await call("/board/signin/code", { method: "POST", form: { email: "dario@example.com", code } });
    expect(r.status).toBe(400);
  });
});

describe("hardening", () => {
  it("a link opened in another browser asks first, and a look does not use it up", async () => {
    await ask();
    const look = await call(linkIn(box.sent[0]));
    expect(look.status).toBe(200);
    expect(await look.text()).toContain("Sign in as dario@example.com?");
    expect(sessionOf(look)).toBeNull();
    const token = linkIn(box.sent[0]).match(/email\/([\w-]+)/)[1];
    const r = await call("/board/signin/email/" + token, { method: "POST", form: { return: "/board/new" } });
    expect(r.status).toBe(303);
    expect(sessionOf(r)).toBeTruthy();
  });
  it("a new link ends the older ones", async () => {
    await ask();
    await env.DB.prepare("UPDATE login_links SET created_at = created_at - 120000").run();
    await ask();
    const r = await open(linkIn(box.sent[0]));
    expect(r.status).toBe(400);
  });
  it("10 wrong codes in a day lock codes for that address, new links included", async () => {
    await ask();
    for (let i = 0; i < 5; i++) await call("/board/signin/code", { method: "POST", form: { email: "dario@example.com", code: "999999" } });
    await env.DB.prepare("UPDATE login_links SET created_at = created_at - 120000").run();
    await ask();
    for (let i = 0; i < 5; i++) await call("/board/signin/code", { method: "POST", form: { email: "dario@example.com", code: "999999" } });
    await env.DB.prepare("UPDATE login_links SET created_at = created_at - 120000").run();
    await ask();
    const r = await call("/board/signin/code", { method: "POST", form: { email: "dario@example.com", code: codeIn(box.sent[2]) } });
    expect(r.status).toBe(400);
  });
});
