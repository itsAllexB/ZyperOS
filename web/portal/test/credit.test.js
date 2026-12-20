// Credit from GitHub: a merged Fixes PR, a release that ships it, the season's end.
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, request, person } from "./helpers.js";

const SECRET = "hooksecret";
let releases, contains, delivery = 0;
beforeEach(async () => {
  await wipe();
  releases = []; contains = {};
  vi.spyOn(globalThis, "fetch").mockImplementation(async (url) => {
    const u = String(url);
    const m = u.match(/^https:\/\/api\.github\.com\/repos\/tarikbc\/ZyperOS\/compare\/(\w+)\.\.\.(.+)$/);
    if (m) return Response.json({ status: (contains[decodeURIComponent(m[2])] || []).includes(m[1]) ? "ahead" : "diverged" });
    if (u.startsWith("https://api.github.com/repos/tarikbc/ZyperOS/releases")) return Response.json(releases);
    if (u.startsWith("https://discord.com/")) return new Response("{}", { status: 200 });
    throw new Error("unexpected fetch " + u);
  });
});
afterEach(() => vi.restoreAllMocks());
async function sign(body) {
  const k = await crypto.subtle.importKey("raw", new TextEncoder().encode(SECRET), { name: "HMAC", hash: "SHA-256" }, false, ["sign"]);
  const s = await crypto.subtle.sign("HMAC", k, new TextEncoder().encode(body));
  return "sha256=" + [...new Uint8Array(s)].map(b => b.toString(16).padStart(2, "0")).join("");
}
async function hook(event, payload) {
  const body = JSON.stringify(payload);
  const worker = (await import("../src/index.js")).default;
  const waits = [];
  await worker.fetch(new Request("https://zyperos.com/board/hooks/github", { method: "POST", body,
    headers: { "X-GitHub-Event": event, "X-GitHub-Delivery": "c" + (++delivery), "X-Hub-Signature-256": await sign(body), "content-type": "application/json" } }),
    { ...env, ORIGIN: "https://zyperos.com", GITHUB_WEBHOOK_SECRET: SECRET, GITHUB_TOKEN: "t", REPO: "tarikbc/ZyperOS" }, { waitUntil: p => waits.push(p) });
  await Promise.all(waits);
}
const merged = (number, body, author = 7) => ({ action: "closed", pull_request: { number, body, draft: false, merged: true, state: "closed", merge_commit_sha: "abc" + number, merged_at: new Date(Date.now() - 60000).toISOString(), user: { id: author, login: "dev" } } });
const rel = (tag, prerelease) => ({ action: "published", release: { tag_name: tag, prerelease, draft: false, published_at: new Date().toISOString(), body: "" } });
const bones = pid => env.DB.prepare("SELECT kind, amount, status, season FROM bones WHERE person_id = ? ORDER BY id").bind(pid).all().then(r => r.results);
const toys = pid => env.DB.prepare("SELECT toy FROM toys WHERE person_id = ? ORDER BY toy").bind(pid).all().then(r => r.results.map(x => x.toy));

async function dev() {
  const d = await person("dev");
  await env.DB.prepare("INSERT INTO identities (provider, provider_id, person_id) VALUES ('github', '7', ?)").bind(d).run();
  return d;
}

describe("a Fixes PR", () => {
  it("merged: its author earns 30 and the Collar Tag; released: 30 more, and the reporter 20", async () => {
    const d = await dev(), rep = await person("rep");
    const id = await request({ status: "progress", kind: "bug", person_id: rep });
    await hook("pull_request", merged(5, `Fixes zyperos.com/board/${id}`));
    expect(await bones(d)).toEqual([{ kind: "pr_merged", amount: 30, status: "ok", season: null }]);
    expect(await toys(d)).toEqual(["tag"]);
    releases = [{ tag_name: "v1.1.3", prerelease: false, draft: false, published_at: new Date().toISOString() }];
    contains["v1.1.3"] = ["abc5"];
    await hook("release", rel("v1.1.3", false));
    expect((await bones(rep)).map(b => [b.kind, b.amount])).toEqual([["bug_fixed", 20]]);
    expect((await bones(d)).map(b => [b.kind, b.amount])).toEqual([["pr_merged", 30], ["pr_released", 30]]);
  });
  it("an idea shipped pays 40, gives the Frisbee and a shout-out", async () => {
    const rep = await person("rep");
    const id = await request({ status: "progress", kind: "idea", person_id: rep, title: "Hold MENU+START" });
    await hook("pull_request", merged(6, `Fixes zyperos.com/board/${id}`, 99));
    releases = [{ tag_name: "v1.1.3", prerelease: false, draft: false, published_at: new Date().toISOString() }];
    contains["v1.1.3"] = ["abc6"];
    await hook("release", rel("v1.1.3", false));
    expect((await bones(rep)).map(b => [b.kind, b.amount])).toEqual([["idea_shipped", 40]]);
    // A final release: the season ends too, and the only one in it is in its top 3
    expect(await toys(rep)).toEqual(["frisbee", "gold"]);
    const s = await env.DB.prepare("SELECT kind, text FROM shouts WHERE person_id = ? AND kind = 'shipped'").bind(rep).first();
    expect(s.text).toContain("Hold MENU+START");
  });
});

describe("the season", () => {
  it("a final release closes it, with the release's bones in it", async () => {
    const rep = await person("rep");
    const id = await request({ status: "progress", kind: "bug", person_id: rep });
    await hook("pull_request", merged(8, `Fixes zyperos.com/board/${id}`, 99));
    releases = [{ tag_name: "v1.1.3", prerelease: false, draft: false, published_at: new Date().toISOString() }];
    contains["v1.1.3"] = ["abc8"];
    await hook("release", rel("v1.1.3", false));
    expect((await bones(rep))[0].season).toBe("1.1.3");
    expect(JSON.parse((await env.DB.prepare("SELECT value FROM settings WHERE key = 'thanks:1.1.3'").first()).value)).toEqual(["rep"]);
  });
  it("an rc does not end it", async () => {
    const rep = await person("rep");
    const { award } = await import("../src/bones.js");
    await award(env, rep, "bug_ok", "req:1", 10);
    releases = [{ tag_name: "v1.1.3-rc.1", prerelease: true, draft: false, published_at: new Date().toISOString() }];
    await hook("release", rel("v1.1.3-rc.1", true));
    expect((await bones(rep))[0].season).toBe(null);
  });
});
