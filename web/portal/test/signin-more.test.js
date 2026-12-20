// Sign in with Google and Apple: no email is sent, so the Board stays on the
// free plan; email sign-in is off unless SEND_EMAIL is "on".
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn } from "./helpers.js";

const b64u = o => btoa(typeof o === "string" ? o : JSON.stringify(o)).replace(/\+/g, "-").replace(/\//g, "_").replace(/=+$/, "");
const jwt = payload => `${b64u({ alg: "RS256" })}.${b64u(payload)}.sig`;
const fromB64u = s => Uint8Array.from(atob(s.replace(/-/g, "+").replace(/_/g, "/") + "===".slice((s.length + 3) % 4)), c => c.charCodeAt(0));
let keys, pem, google, apple, sent;
beforeEach(async () => {
  await wipe();
  keys = await crypto.subtle.generateKey({ name: "ECDSA", namedCurve: "P-256" }, true, ["sign", "verify"]);
  const der = new Uint8Array(await crypto.subtle.exportKey("pkcs8", keys.privateKey));
  pem = `-----BEGIN PRIVATE KEY-----\n${btoa(String.fromCharCode(...der)).match(/.{1,64}/g).join("\n")}\n-----END PRIVATE KEY-----`;
  const t = Math.floor(Date.now() / 1000);
  google = { iss: "https://accounts.google.com", aud: "goog-id", sub: "1098", email: "Ana@Gmail.com", email_verified: true, given_name: "Ana", name: "Ana Lima", exp: t + 300 };
  apple = { iss: "https://appleid.apple.com", aud: "com.zyperos.board", sub: "000123.abc", exp: t + 300 };
  sent = {};
  vi.spyOn(globalThis, "fetch").mockImplementation(async (url, init) => {
    const u = String(url);
    if (u === "https://oauth2.googleapis.com/token") { sent.google = Object.fromEntries(new URLSearchParams(init.body)); return Response.json({ id_token: jwt(google) }); }
    if (u === "https://appleid.apple.com/auth/token") { sent.apple = Object.fromEntries(new URLSearchParams(init.body)); return Response.json({ id_token: jwt(apple) }); }
    throw new Error("unexpected fetch " + u);
  });
});
afterEach(() => vi.restoreAllMocks());

const ENV = () => ({ GOOGLE_CLIENT_ID: "goog-id", GOOGLE_CLIENT_SECRET: "goog-secret", APPLE_SERVICES_ID: "com.zyperos.board", APPLE_TEAM_ID: "TEAM123456", APPLE_KEY_ID: "KEY1234567", APPLE_PRIVATE_KEY: pem });
async function signIn(provider, { ret = "/board/new", cookie } = {}) {
  const start = await call(`/board/signin/${provider}?return=${encodeURIComponent(ret)}`, { cookie, envOver: ENV() });
  expect(start.status).toBe(303);
  const to = new URL(start.headers.get("location"));
  const o = start.headers.get("set-cookie").match(/zb_o=[^;]+/)[0];
  const back = await call(`/board/signin/${provider}/callback?code=c&state=${to.searchParams.get("state")}`, { cookie: [o, cookie].filter(Boolean).join("; "), envOver: ENV() });
  return { to, back };
}
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();

describe("Google", () => {
  it("asks Google for the name and email, then the new person picks a name", async () => {
    const { to, back } = await signIn("google");
    expect(to.origin + to.pathname).toBe("https://accounts.google.com/o/oauth2/v2/auth");
    expect(to.searchParams.get("client_id")).toBe("goog-id");
    expect(to.searchParams.get("scope")).toBe("openid email profile");
    expect(to.searchParams.get("redirect_uri")).toBe("https://zyperos.com/board/signin/google/callback");
    expect(sent.google.client_secret).toBe("goog-secret");
    expect(back.status).toBe(303);
    expect(back.headers.get("location")).toBe("/board/signin/name?return=%2Fboard%2Fnew");
    const p = await one("SELECT p.name, p.email, p.seasoned_at - p.created_at AS wait FROM people p JOIN identities i ON i.person_id = p.id WHERE i.provider = 'google' AND i.provider_id = '1098'");
    expect(p).toEqual({ name: "Ana", email: "ana@gmail.com", wait: 30 * 86400000 });
  });
  it("the second time goes straight back", async () => {
    await signIn("google");
    const { back } = await signIn("google");
    expect(back.headers.get("location")).toBe("/board/new");
    expect((await one("SELECT COUNT(*) AS n FROM people")).n).toBe(1);
  });
  it("keeps no email Google has not checked", async () => {
    google.email_verified = false;
    await signIn("google");
    expect((await one("SELECT email FROM people")).email).toBe(null);
  });
  it("trusts an email only from Gmail or a Google Workspace domain (hd), as Google says", async () => {
    google.email = "ana@example.com";
    await signIn("google");
    expect((await one("SELECT email FROM people")).email).toBe(null);
    await wipe();
    google.hd = "example.com";
    await signIn("google");
    expect((await one("SELECT email FROM people")).email).toBe("ana@example.com");
  });
  it("never joins someone else's account by an email Google cannot vouch for", async () => {
    const id = (await env.DB.prepare("INSERT INTO people (name, email, created_at) VALUES ('Victim', 'boss@example.com', 1) RETURNING id").first()).id;
    google.email = "boss@example.com";
    await signIn("google");
    expect((await one("SELECT person_id FROM identities WHERE provider = 'google'")).person_id).not.toBe(id);
  });
  it("refuses a token for another app, from another issuer, or out of date", async () => {
    for (const bad of [{ aud: "other" }, { iss: "https://evil.example" }, { exp: 1 }]) {
      Object.assign(google, bad);
      expect((await signIn("google")).back.status).toBe(400);
      google.aud = "goog-id"; google.iss = "accounts.google.com"; google.exp = Math.floor(Date.now() / 1000) + 300;
    }
    expect((await one("SELECT COUNT(*) AS n FROM people")).n).toBe(0);
  });
});

describe("Apple", () => {
  it("asks for nothing (so Apple answers with a link), proves the Board with a signed key, then the person picks a name", async () => {
    const { to, back } = await signIn("apple");
    expect(to.origin + to.pathname).toBe("https://appleid.apple.com/auth/authorize");
    expect(to.searchParams.get("client_id")).toBe("com.zyperos.board");
    expect(to.searchParams.get("response_mode")).toBe("query");
    expect(to.searchParams.has("scope")).toBe(false);
    const [h, p, s] = sent.apple.client_secret.split(".");
    expect(JSON.parse(new TextDecoder().decode(fromB64u(h)))).toEqual({ alg: "ES256", kid: "KEY1234567", typ: "JWT" });
    const claims = JSON.parse(new TextDecoder().decode(fromB64u(p)));
    expect([claims.iss, claims.sub, claims.aud]).toEqual(["TEAM123456", "com.zyperos.board", "https://appleid.apple.com"]);
    expect(claims.exp - claims.iat).toBeLessThanOrEqual(600);
    expect(await crypto.subtle.verify({ name: "ECDSA", hash: "SHA-256" }, keys.publicKey, fromB64u(s), new TextEncoder().encode(`${h}.${p}`))).toBe(true);
    expect(back.headers.get("location")).toBe("/board/signin/name?return=%2Fboard%2Fnew");
    expect(await one("SELECT name, email FROM people")).toEqual({ name: "New member", email: null });
  });
  it("the name page starts empty and focused, with a placeholder (Apple gives no name)", async () => {
    const { back } = await signIn("apple");
    const c = back.headers.getSetCookie().map(x => x.split(";")[0]).join("; ");
    const h = await (await call(back.headers.get("location"), { cookie: c })).text();
    expect(h).toMatch(/<input id="name" name="name" value="" placeholder="Your name or nickname" maxlength="32" required autofocus>/);
  });
  it("a Google first name stays filled in, and the box is focused", async () => {
    const { back } = await signIn("google");
    const c = back.headers.getSetCookie().map(x => x.split(";")[0]).join("; ");
    const h = await (await call(back.headers.get("location"), { cookie: c })).text();
    expect(h).toMatch(/<input id="name" name="name" value="Ana" placeholder="Your name or nickname" maxlength="32" required autofocus>/);
  });
  it("refuses a token for another app", async () => {
    apple.aud = "com.other";
    expect((await signIn("apple")).back.status).toBe(400);
  });
});

describe("the sign-in page", () => {
  it("offers Discord, GitHub, Google and Apple, and no email when email sign-in is off", async () => {
    const h = await (await call("/board/signin", { envOver: { ...ENV(), SEND_EMAIL: "" } })).text();
    for (const p of ["discord", "github", "google", "apple"]) expect(h).toContain(`href="/board/signin/${p}?return=`);
    expect(h).toContain("Continue with Google");
    expect(h).toContain("Continue with Apple");
    expect(h).not.toContain('action="/board/signin/email"');
    expect((await call("/board/signin/email", { method: "POST", form: { email: "a@b.co" }, envOver: { SEND_EMAIL: "" } })).status).toBe(404);
  });
  it("leaves out a way that is not set up", async () => {
    const h = await (await call("/board/signin", { envOver: { SEND_EMAIL: "" } })).text();
    expect(h).not.toContain("/board/signin/google");
    expect(h).not.toContain("/board/signin/apple");
  });
  it("shows the email form when email sign-in is on", async () => {
    expect(await (await call("/board/signin", { envOver: { SEND_EMAIL: "on" } })).text()).toContain('action="/board/signin/email"');
  });
  it("your page shows each way with its logo, and adds the others as logo buttons", async () => {
    const [c, id] = await signedIn("sami");
    await env.DB.prepare("INSERT INTO identities (provider, provider_id, person_id, login) VALUES ('github', 'g1', ?, 'sami-dev'), ('apple', 'a1', ?, NULL)").bind(id, id).run();
    const h = await (await call("/board/me", { cookie: c, envOver: ENV() })).text();
    expect(h).toMatch(/<li class="way"><span class="wayic github"><svg[^]*?<\/svg><\/span><span class="wayname"><b>GitHub<\/b><small>sami-dev<\/small><\/span><span class="linked">/);
    expect(h).toMatch(/<li class="way"><span class="wayic apple"><svg[^]*?<\/svg><\/span><span class="wayname"><b>Apple<\/b><\/span>/);
    expect(h).toContain("<h4>Add another way</h4>");
    expect(h).toMatch(/<a class="sso small google" href="\/board\/signin\/google\?link=1&amp;return=%2Fboard%2Fme"><svg/);
    expect(h).toMatch(/<a class="sso small discord" href="\/board\/signin\/discord\?link=1&amp;return=%2Fboard%2Fme"><svg/);
    expect(h).not.toContain('href="/board/signin/apple?link=1');
    expect(h).not.toContain('href="/board/signin/github?link=1');
  });
  it("your page offers to add Google and Apple", async () => {
    const [c] = await signedIn("sami");
    const h = await (await call("/board/me", { cookie: c, envOver: ENV() })).text();
    expect(h).toContain('href="/board/signin/google?link=1&amp;return=%2Fboard%2Fme"');
    expect(h).toContain('href="/board/signin/apple?link=1&amp;return=%2Fboard%2Fme"');
  });
});
