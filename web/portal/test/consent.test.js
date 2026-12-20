// The consent page: a person allows a tool, sees it on their page, and can
// cancel it; a block or a deleted account cancels every tool.
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request } from "./helpers.js";

beforeEach(wipe);
const REDIRECT = "http://localhost:5555/callback";
async function register(name = "Claude Code") {
  const r = await call("/board/oauth/register", { method: "POST", headers: { "content-type": "application/json", Origin: "" },
    body: JSON.stringify({ client_name: name, redirect_uris: [REDIRECT], token_endpoint_auth_method: "none", grant_types: ["authorization_code", "refresh_token"], response_types: ["code"] }) });
  return (await r.json()).client_id;
}
async function authorizeUrl(client) {
  const verifier = "v".repeat(50);
  const d = new Uint8Array(await crypto.subtle.digest("SHA-256", new TextEncoder().encode(verifier)));
  const challenge = btoa(String.fromCharCode(...d)).replace(/\+/g, "-").replace(/\//g, "_").replace(/=+$/, "");
  return "/board/oauth/authorize?" + new URLSearchParams({ response_type: "code", client_id: client, redirect_uri: REDIRECT, scope: "board:read", state: "st8", code_challenge: challenge, code_challenge_method: "S256", resource: "https://zyperos.com/board/mcp" });
}
const cookiesOf = r => r.headers.getSetCookie().map(c => c.split(";")[0]).join("; ");
async function consentPage(cookie, client) {
  const r = await call(await authorizeUrl(client), { cookie });
  const html = await r.text();
  return { r, html, handle: (html.match(/name="handle" value="([^"]+)"/) || [])[1], bind: cookiesOf(r) };
}
async function allow(cookie, client, form = {}) {
  const { handle, bind } = await consentPage(cookie, client);
  return call("/board/oauth/authorize", { method: "POST", cookie: [cookie, bind].join("; "), form: { handle, action: "allow", ...form } });
}

describe("the consent page", () => {
  it("asks a signed-out person to sign in first, then comes back", async () => {
    const client = await register();
    const url = await authorizeUrl(client);
    const r = await call(url);
    expect(r.status).toBe(303);
    expect(r.headers.get("location")).toBe("/board/signin?return=" + encodeURIComponent(url));
  });
  it("shows the tool in a card: its address, who you are, what it may do, approving off; a maintainer is warned", async () => {
    const client = await register("Claude Code");
    const [c] = await signedIn("joshua");
    const { html } = await consentPage(c, client);
    expect(html).not.toContain('name="approve_now"');
    expect(html).toContain('<section class="idcard">');
    expect(html).toContain("<h1>Claude Code</h1>");
    expect(html).toContain('<span class="hostb">localhost:5555</span>');
    expect(html).toContain("A program on this computer");
    expect(html).toContain("Signed in as <b>joshua</b>");
    expect(html).toContain("<h2>It may</h2>");
    expect(html).toContain("Read the Board as you");
    expect(html).toMatch(/<input type="checkbox" role="switch" name="approve" value="1"(?![^>]*checked)/);
    expect(html).toContain("Approve in your browser");
    expect(html).toContain('<button class="btn pri big full" name="action" value="allow">Allow Claude Code</button>');
    expect(html).toContain('<button class="btn textonly" name="action" value="deny">Cancel</button>');
    expect(html).not.toContain("You are a maintainer");
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    expect((await consentPage(m, client)).html).toContain("<b>You are a maintainer</b>It acts with your role. Its public changes wait as drafts until you approve them here.");
    expect((await consentPage(m, client)).html).toMatch(/<input type="checkbox" role="switch" name="approve_now" value="1"(?![^>]*checked)/);
  });
  it("names a web address as one, not as a program on this computer", async () => {
    const { consentBody } = await import("../src/oauth/consent.js");
    const h = String(consentBody({ clientName: "A web tool", redirectHost: "tool.example.com", redirectIsLoopback: false }, { name: "joshua" }, false, "h1"));
    expect(h).toContain('<span class="hostb">tool.example.com</span>');
    expect(h).not.toContain("A program on this computer");
    expect(h).toContain("A website. After Allow, you go back there.");
  });
  it("Allow sends the code back to the tool, with its state", async () => {
    const client = await register();
    const [c] = await signedIn("joshua");
    const r = await allow(c, client);
    expect(r.status).toBe(302);
    const to = new URL(r.headers.get("location"));
    expect(to.origin + to.pathname).toBe(REDIRECT);
    expect(to.searchParams.get("state")).toBe("st8");
    expect(to.searchParams.get("code")).toBeTruthy();
  });
  it("refuses a form without this browser's binding", async () => {
    const client = await register();
    const [c] = await signedIn("joshua");
    const { handle } = await consentPage(c, client);
    expect((await call("/board/oauth/authorize", { method: "POST", cookie: c, form: { handle, action: "allow" } })).status).toBe(403);
  });
  it("a blocked person cannot allow a tool", async () => {
    const client = await register();
    const [c, p] = await signedIn("spam");
    await env.DB.prepare("UPDATE people SET blocked = 1 WHERE id = ?").bind(p).run();
    expect((await allow(c, client)).status).toBe(403);
  });
});

describe("connected tools", () => {
  it("your page lists the tool, and Cancel removes it", async () => {
    const client = await register("Claude Code");
    const [c] = await signedIn("joshua");
    await allow(c, client, { approve: "1" });
    const me = await (await call("/board/me", { cookie: c })).text();
    expect(me).toContain("Connected tools");
    expect(me).toMatch(/Claude Code[^]*?Read, change, approve/);
    const id = me.match(/name="grant" value="([^"]+)"/)[1];
    await call("/board/me/tools/cancel", { method: "POST", cookie: c, form: { grant: id } });
    expect(await (await call("/board/me", { cookie: c })).text()).not.toContain(`value="${id}"`);
  });
  it("a block cancels every tool of that person", async () => {
    const client = await register();
    const [c, p] = await signedIn("spam");
    await allow(c, client);
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const r = await request({ person_id: p });
    await call(`/board/inbox/${r}/block`, { method: "POST", cookie: m });
    const kv = await env.OAUTH_KV.list({ prefix: "grant:" + p + ":" });
    expect(kv.keys.length).toBe(0);
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM mcp_grants WHERE person_id = ?").bind(p).first()).n).toBe(0);
  });
  it("Allow keeps the grant in the Board's database at once (the store's list can lag a minute)", async () => {
    const client = await register("Claude Code");
    const [c, p] = await signedIn("joshua");
    await allow(c, client, { approve: "1" });
    const row = await env.DB.prepare("SELECT id, person_id, client, scope FROM mcp_grants").first();
    expect(row).toMatchObject({ person_id: p, client: "Claude Code", scope: "board:read board:write board:approve" });
    const kv = await env.OAUTH_KV.list({ prefix: "grant:" + p + ":" });
    expect(kv.keys.map(k => k.name)).toEqual([`grant:${p}:${row.id}`]);
  });
  it("your page lists a grant the store's list does not show yet, and Cancel ends it", async () => {
    const [c, p] = await signedIn("joshua");
    await env.DB.prepare("INSERT INTO mcp_grants (id, person_id, client, scope, created_at) VALUES ('g-new', ?, 'Claude Code', 'board:read board:write', ?)").bind(p, Date.now()).run();
    const me = await (await call("/board/me", { cookie: c })).text();
    expect(me).toMatch(/Claude Code[^]*?Read, change[^]*?name="grant" value="g-new"/);
    await call("/board/me/tools/cancel", { method: "POST", cookie: c, form: { grant: "g-new" } });
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM mcp_grants").first()).n).toBe(0);
  });
  it("Cancel cannot touch another person's grant", async () => {
    const [c] = await signedIn("joshua");
    const [, q] = await signedIn("kai");
    await env.DB.prepare("INSERT INTO mcp_grants (id, person_id, client, scope, created_at) VALUES ('g-kai', ?, 'Tool', 'board:read', 1)").bind(q).run();
    await call("/board/me/tools/cancel", { method: "POST", cookie: c, form: { grant: "g-kai" } });
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM mcp_grants").first()).n).toBe(1);
  });
});
