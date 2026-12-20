// Pull requests from outside with no Board item: the webhook keeps them, the
// review queue lists them, and a maintainer links one to an item, makes an
// item from it in the author's name, or sets it aside
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, request, person, signedIn } from "./helpers.js";
const SECRET = "hooksecret";
let delivery = 0;
beforeEach(async () => {
  await wipe();
  await env.DB.prepare("DELETE FROM unlinked_prs").run();
  posted = [];
  vi.spyOn(globalThis, "fetch").mockImplementation(async (url, init) => {
    if (String(url).includes("/releases")) return Response.json([]);
    if (String(url).startsWith("https://discord.com/api/")) { posted.push({ url: String(url), body: JSON.parse(init.body) }); return Response.json({ id: "1" }); }
    throw new Error("unexpected fetch " + url);
  });
});
afterEach(() => vi.restoreAllMocks());
let posted = [];
async function hook(payload, extra = {}) {
  const body = JSON.stringify(payload);
  const k = await crypto.subtle.importKey("raw", new TextEncoder().encode(SECRET), { name: "HMAC", hash: "SHA-256" }, false, ["sign"]);
  const sig = "sha256=" + [...new Uint8Array(await crypto.subtle.sign("HMAC", k, new TextEncoder().encode(body)))].map(b => b.toString(16).padStart(2, "0")).join("");
  const worker = (await import("../src/index.js")).default;
  const waits = [];
  const r = await worker.fetch(new Request("https://zyperos.com/board/hooks/github", { method: "POST", body,
    headers: { "X-GitHub-Event": "pull_request", "X-GitHub-Delivery": "u" + (++delivery), "X-Hub-Signature-256": sig, "content-type": "application/json" } }),
    { ...env, ORIGIN: "https://zyperos.com", GITHUB_WEBHOOK_SECRET: SECRET, GITHUB_TOKEN: "t", REPO: "tarikbc/ZyperOS", ...extra }, { waitUntil: p => waits.push(p) });
  await Promise.all(waits);
  return r;
}
const pr = (number, body, o = {}) => ({ action: o.action || "opened", pull_request: { number, body, title: o.title || "Add a thing", html_url: `https://github.com/tarikbc/ZyperOS/pull/${number}`,
  draft: false, merged: !!o.merged, state: o.merged || o.closed ? "closed" : "open", merge_commit_sha: o.merged ? "abc" : null, merged_at: o.merged ? new Date().toISOString() : null,
  author_association: o.assoc || "CONTRIBUTOR", user: { id: o.author || 77, login: o.login || "outsider", type: o.type || "User" } } });
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
const count = async () => (await one("SELECT COUNT(*) AS n FROM unlinked_prs")).n;

describe("the webhook keeps outside PRs with no Board item", () => {
  it("keeps one from outside, and lets it go once its description links an item", async () => {
    const id = await request({ status: "accepted" });
    await hook(pr(500, "Adds a thing"));
    expect(await one("SELECT number, title, author_login, state FROM unlinked_prs")).toEqual({ number: 500, title: "Add a thing", author_login: "outsider", state: "open" });
    await hook(pr(500, `Fixes zyperos.com/board/${id}`, { action: "edited" }));
    expect(await count()).toBe(0);
  });
  it("leaves out the maintainers' own PRs and bots", async () => {
    await hook(pr(501, "", { assoc: "OWNER" }));
    await hook(pr(502, "", { assoc: "COLLABORATOR" }));
    await hook(pr(503, "", { type: "Bot" }));
    expect(await count()).toBe(0);
  });
  it("forgets one closed without a merge, and keeps one merged", async () => {
    await hook(pr(504, ""));
    await hook(pr(504, "", { action: "closed", closed: true }));
    expect(await count()).toBe(0);
    await hook(pr(505, ""));
    await hook(pr(505, "", { action: "closed", merged: true }));
    expect(await one("SELECT state FROM unlinked_prs WHERE number = 505")).toEqual({ state: "merged" });
  });
});

describe("#mod-log hears of a new one only after an hour (review-wait.test.js)", () => {
  it("nothing on arrival", async () => {
    await hook(pr(520, "", { title: "Faster scraper", login: "cocaodev" }), { DISCORD_TOKEN: "b", DISCORD_REVIEW_ID: "MOD" });
    expect(posted).toHaveLength(0);
  });
});

describe("the review queue", () => {
  it("lists them for moderators, with Link, Make an item and Not needed", async () => {
    const [c] = await signedIn("tarik", { github: "tarikbc", maint: true });
    await hook(pr(510, "", { title: "Faster scraper" }));
    const h = await (await call("/board/inbox", { cookie: c })).text();
    expect(h).toContain("Pull requests without a Board item");
    expect(h).toContain("Faster scraper");
    expect(h).toContain('action="/board/inbox/pr/510/link"');
    expect(h).toContain('action="/board/inbox/pr/510/make"');
    expect(h).toContain('action="/board/inbox/pr/510/dismiss"');
  });
  it("links one to an item, and the link holds when the description changes", async () => {
    const [c] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const id = await request({ status: "accepted" });
    await hook(pr(511, ""));
    expect((await call("/board/inbox/pr/511/link", { method: "POST", cookie: c, form: { item: String(id), rel: "fixes" } })).status).toBe(303);
    expect(await one("SELECT request_id, rel, state FROM prs WHERE number = 511")).toEqual({ request_id: id, rel: "fixes", state: "open" });
    expect(await count()).toBe(0);
    await hook(pr(511, "Now with tests", { action: "edited" }));
    expect(await one("SELECT request_id FROM prs WHERE number = 511")).toEqual({ request_id: id });
    expect(await count()).toBe(0);
    await hook(pr(511, "Now with tests", { action: "closed", merged: true }));
    expect(await one("SELECT state, merge_sha FROM prs WHERE number = 511")).toEqual({ state: "merged", merge_sha: "abc" });
  });
  it("credits the author when a merged PR is linked", async () => {
    const [c] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const dev = await person("dev");
    await env.DB.prepare("INSERT INTO identities (provider, provider_id, person_id, login) VALUES ('github', '77', ?, 'outsider')").bind(dev).run();
    const id = await request({ status: "accepted", area: "site" });
    await hook(pr(512, ""));
    await hook(pr(512, "", { action: "closed", merged: true }));
    await call("/board/inbox/pr/512/link", { method: "POST", cookie: c, form: { item: String(id), rel: "fixes" } });
    expect(await one("SELECT COUNT(*) AS n FROM bones WHERE person_id = ? AND kind = 'pr_merged'", dev)).toEqual({ n: 1 });
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "released" });
  });
  it("refuses a link to an item that is not on the board", async () => {
    const [c] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const id = await request({ status: "hidden" });
    await hook(pr(513, ""));
    await call("/board/inbox/pr/513/link", { method: "POST", cookie: c, form: { item: String(id), rel: "fixes" } });
    expect(await one("SELECT COUNT(*) AS n FROM prs WHERE number = 513")).toEqual({ n: 0 });
    expect(await count()).toBe(1);
  });
  it("makes an item from one, in the author's name, linked to it", async () => {
    const [c] = await signedIn("tarik", { github: "tarikbc", maint: true });
    await hook(pr(514, "", { title: "Battery percent in the bar" }));
    await call("/board/inbox/pr/514/make", { method: "POST", cookie: c, form: { kind: "idea" } });
    const r = await one("SELECT id, kind, title, status, person_id, origin_provider, origin_id, origin_name, origin_url FROM requests");
    expect(r).toMatchObject({ kind: "idea", title: "Battery percent in the bar", status: "accepted", person_id: null, origin_provider: "github", origin_id: "77", origin_name: "outsider", origin_url: "https://github.com/tarikbc/ZyperOS/pull/514" });
    expect(await one("SELECT request_id, rel FROM prs WHERE number = 514")).toEqual({ request_id: r.id, rel: "fixes" });
    expect(await count()).toBe(0);
  });
  it("sets one aside with Not needed, and only maintainers act", async () => {
    const [c] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const [d] = await signedIn("dev", { github: "dev" });
    await hook(pr(515, ""));
    expect((await call("/board/inbox/pr/515/dismiss", { method: "POST", cookie: d })).status).toBe(404);
    expect(await one("SELECT dismissed FROM unlinked_prs")).toEqual({ dismissed: 0 });
    await call("/board/inbox/pr/515/dismiss", { method: "POST", cookie: c });
    expect(await one("SELECT dismissed FROM unlinked_prs")).toEqual({ dismissed: 1 });
    expect(await (await call("/board/inbox", { cookie: c })).text()).not.toContain("/board/inbox/pr/515/");
  });
});
