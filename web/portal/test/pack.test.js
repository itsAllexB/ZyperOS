// The profile's rank, bones and toy box; a public profile; the season page.
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, person } from "./helpers.js";
import { award, giveToy } from "../src/bones.js";
import { createRun } from "../src/runs.js";

const ctx = { waitUntil() {} };
let m;
beforeEach(async () => { await wipe(); [m] = await signedIn("tarik", { github: "tarikbc", maint: true }); });
const text = r => r.text();

describe("your page", () => {
  it("shows your rank, your bones and what the next rank needs", async () => {
    const [c, p] = await signedIn("joshua");
    await award(env, p, "bug_fixed", "req:1", 60);
    const h = await text(await call("/board/me", { cookie: c }));
    expect(h).toContain("Barker");
    expect(h).toMatch(/60<\/b>\s*<span>bones in all/);
    expect(h).toContain("Next: <b>Fetcher</b> at 200 bones");
  });
  it("the toy box shows what you have, and hides the secret toy until found", async () => {
    const [c, p] = await signedIn("joshua");
    await giveToy(env, ctx, p, "ball");
    const h = await text(await call("/board/me", { cookie: c }));
    expect(h).toMatch(/class="toy got"[^]*?Tennis Ball/);
    expect(h).not.toContain("Squeaky Duck");
    expect(h).toContain("A secret toy");
  });
  it("bones on the way and taken back say why", async () => {
    const [c, p] = await signedIn("joshua");
    await award(env, p, "answer", "report:1:1", 2, { held: true });
    await award(env, p, "bug_ok", "req:9", 10);
    const id = (await env.DB.prepare("SELECT id FROM bones WHERE kind = 'bug_ok'").first()).id;
    await call(`/board/u/${p}/takeback`, { method: "POST", cookie: m, form: { id: String(id), reason: "It was a duplicate" } });
    const h = await text(await call("/board/me", { cookie: c }));
    expect(h).toContain("on the way");
    expect(h).toContain("Taken back: It was a duplicate");
  });
  it("turns Zyper's shout-outs off and on", async () => {
    const [c, p] = await signedIn("joshua");
    await call("/board/me/shoutouts", { method: "POST", cookie: c, form: { on: "0" } });
    expect((await env.DB.prepare("SELECT shoutouts FROM people WHERE id = ?").bind(p).first()).shoutouts).toBe(0);
  });
});

describe("a public profile", () => {
  it("shows the rank and toys, not the private parts", async () => {
    const p = await person("joshua");
    await award(env, p, "bug_ok", "req:1", 10);
    const h = await text(await call(`/board/u/${p}`));
    expect(h).toContain("joshua");
    expect(h).toContain("Pup");
    expect(h).not.toContain("takeback");
  });
  it("is not found for someone blocked", async () => {
    const p = await person("spam");
    await env.DB.prepare("UPDATE people SET blocked = 1 WHERE id = ?").bind(p).run();
    expect((await call(`/board/u/${p}`)).status).toBe(404);
  });
  it("only a maintainer takes bones back", async () => {
    const [c] = await signedIn("other");
    const p = await person("joshua");
    await award(env, p, "bug_ok", "req:1", 10);
    expect((await call(`/board/u/${p}/takeback`, { method: "POST", cookie: c, form: { id: "1", reason: "x" } })).status).toBe(404);
  });
});

describe("the pack", () => {
  it("lists this season's bones, most first, and the rc's fetch quests", async () => {
    const a = await person("moroboshi69"), b = await person("joshua");
    await award(env, a, "bug_ok", "req:1", 30);
    await award(env, b, "bug_ok", "req:2", 10);
    await createRun(env, "1.1.3-rc.1", "## Please test\n\n1. **Install and start.** It starts.\n");
    const r = await env.DB.prepare("INSERT INTO reports (version, person_id, handheld, created_at, sent_at) VALUES ('1.1.3-rc.1', ?, 'R36S', 1, 1) RETURNING id").bind(b).first();
    const h = await text(await call("/board/pack"));
    // The leader stands in the middle of the podium, second place on its left
    expect(h).toMatch(/class="step second"[^]*?joshua[^]*?class="step first"[^]*?moroboshi69/);
    expect(h).toContain("Fetch quests for 1.1.3-rc.1");
    expect(h).toContain("Test 1 on the R36S");
  });
});

describe("the Founding Pack toy", () => {
  it("is hidden: only the people who have it see it, and others see no sign of it", async () => {
    const [c, p] = await signedIn("joshua");
    expect(await text(await call("/board/me", { cookie: c }))).not.toContain("Founding Pack");
    await giveToy(env, ctx, p, "founding");
    expect(await text(await call("/board/me", { cookie: c }))).toMatch(/class="toy got"[^]*?Founding Pack/);
  });
});
