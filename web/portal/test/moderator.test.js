// Moderators (the Discord Moderator role): they keep the Board clean, but
// do not run it: no accept, block, plans, tests or edits.
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request } from "./helpers.js";
import { refreshMod } from "../src/discord.js";

beforeEach(wipe);
afterEach(() => vi.restoreAllMocks());
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
async function mod() {
  const [c, id] = await signedIn("mia");
  await env.DB.prepare("UPDATE people SET is_mod = 1, mod_checked_at = ? WHERE id = ?").bind(Date.now(), id).run();
  return [c, id];
}

describe("what a moderator may do", () => {
  it("sees To review, closes, merges, hides, and asks a reporter", async () => {
    const [c] = await mod();
    expect((await call("/board/inbox", { cookie: c })).status).toBe(200);
    const a = await request({ status: "new", title: "Spam" });
    await call(`/board/inbox/${a}/close`, { method: "POST", cookie: c, form: { reason: "Not planned: it does not fit ZyperOS" } });
    expect((await one("SELECT status FROM requests WHERE id = ?", a)).status).toBe("closed");
    const t = await request({ status: "accepted" }), d = await request({ status: "new" });
    await call(`/board/inbox/${d}/merge/${t}`, { method: "POST", cookie: c });
    expect((await one("SELECT status FROM requests WHERE id = ?", d)).status).toBe("merged");
    const h = await request({ status: "new" });
    await call(`/board/inbox/${h}/hide`, { method: "POST", cookie: c });
    expect((await one("SELECT status FROM requests WHERE id = ?", h)).status).toBe("hidden");
    const q = await request({ status: "accepted", kind: "bug" });
    await call(`/board/${q}/ask`, { method: "POST", cookie: c, form: { need: "logs" } });
    expect((await one("SELECT asked FROM requests WHERE id = ?", q)).asked).toBeTruthy();
  });
  it("cannot accept, block, plan, edit, or read logs", async () => {
    const [c] = await mod();
    const n = await request({ status: "new", person_id: (await signedIn("rep"))[1] });
    for (const [path, form] of [[`/board/inbox/${n}/accept`, {}], [`/board/inbox/${n}/block`, {}], [`/board/${n}/plan`, { planned_for: "1.1.3" }], [`/board/${n}/edit`, { title: "x" }]])
      expect((await call(path, { method: "POST", cookie: c, form })).status).toBe(404);
    expect((await one("SELECT status FROM requests WHERE id = ?", n)).status).toBe("new");
    expect(await (await call("/board/inbox", { cookie: c })).text()).not.toContain(">Accept<");
  });
});

describe("the role comes from Discord", () => {
  const E = () => ({ ...env, DISCORD_GUILD_ID: "G", DISCORD_TOKEN: "b" });
  it("a member with the Moderator role becomes a moderator; without it, not", async () => {
    const [, id] = await signedIn("mia");
    await env.DB.prepare("INSERT INTO identities (provider, provider_id, person_id) VALUES ('discord', 'D9', ?)").bind(id).run();
    let roles = ["MOD"];
    vi.spyOn(globalThis, "fetch").mockImplementation(async url => {
      const u = String(url);
      if (u.endsWith("/guilds/G/roles")) return Response.json([{ id: "MOD", name: "Moderator" }, { id: "T", name: "Tester" }]);
      if (u.endsWith("/guilds/G/members/D9")) return Response.json({ roles });
      return new Response("{}");
    });
    await refreshMod(E(), id);
    expect((await one("SELECT is_mod FROM people WHERE id = ?", id)).is_mod).toBe(1);
    roles = ["T"];
    await refreshMod(E(), id);
    expect((await one("SELECT is_mod FROM people WHERE id = ?", id)).is_mod).toBe(0);
  });
});

describe("moderator limits", () => {
  it("a blocked moderator is no moderator", async () => {
    const [c, id] = await mod();
    await env.DB.prepare("UPDATE people SET blocked = 1 WHERE id = ?").bind(id).run();
    expect((await call("/board/inbox", { cookie: c })).status).toBe(404);
  });
  it("does not touch hidden items or drafts", async () => {
    const [c] = await mod();
    for (const st of ["hidden", "draft"]) {
      const h = await request({ status: st });
      await call(`/board/inbox/${h}/close`, { method: "POST", cookie: c, form: { reason: "Not planned: it does not fit ZyperOS" } });
      expect((await one("SELECT status FROM requests WHERE id = ?", h)).status).toBe(st);
    }
    const t = await request({ status: "hidden" }), d = await request({ status: "new" });
    await call(`/board/inbox/${d}/merge/${t}`, { method: "POST", cookie: c });
    expect((await one("SELECT status FROM requests WHERE id = ?", d)).status).toBe("new");
  });
  it("cannot count the bones of their own test report", async () => {
    const [c, id] = await mod();
    await env.DB.prepare("INSERT INTO runs (version, created_at) VALUES ('1.1.3-rc.1', 1)").run();
    const rep = (await env.DB.prepare("INSERT INTO reports (version, person_id, handheld, created_at, sent_at) VALUES ('1.1.3-rc.1', ?, 'R36S', 1, 1) RETURNING id").bind(id).first()).id;
    expect((await call(`/board/t/1.1.3-rc.1/report/${rep}/count`, { method: "POST", cookie: c })).status).toBe(404);
    expect((await one("SELECT checked FROM reports WHERE id = ?", rep)).checked).toBe(0);
  });
});

describe("a report is checked once", () => {
  it("a report marked not real cannot be counted later", async () => {
    const [c] = await mod();
    const [, rep] = await signedIn("tester");
    await env.DB.prepare("INSERT INTO runs (version, created_at) VALUES ('1.1.3-rc.1', 1)").run();
    const r = (await env.DB.prepare("INSERT INTO reports (version, person_id, handheld, created_at, sent_at, checked) VALUES ('1.1.3-rc.1', ?, 'R36S', 1, 1, 2) RETURNING id").bind(rep).first()).id;
    expect((await call(`/board/t/1.1.3-rc.1/report/${r}/count`, { method: "POST", cookie: c })).status).toBe(404);
    expect((await one("SELECT checked FROM reports WHERE id = ?", r)).checked).toBe(2);
  });
});
