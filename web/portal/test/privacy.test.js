import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request, vote } from "./helpers.js";

beforeEach(wipe);
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();

describe("privacy", () => {
  it("says what is kept, and that nothing tracks you", async () => {
    const t = await (await call("/board/privacy")).text();
    for (const w of ["name", "email", "Discord", "GitHub", "pictures", "no tracking"]) expect(t).toContain(w);
    expect(await (await call("/board")).text()).toContain('href="/board/privacy"');
  });
});

describe("deleting an account", () => {
  it("asks first", async () => {
    const [c] = await signedIn();
    const t = await (await call("/board/me/delete", { cookie: c })).text();
    expect(t).toContain("Delete your account?");
    expect(t).toContain('action="/board/me/delete"');
  });
  it("removes the email, the sign-ins and the sessions; posts stay as deleted user; votes, bones and account dates go", async () => {
    const [c, p] = await signedIn("dario", { email: "d@example.com" });
    await env.DB.prepare("INSERT INTO identities (provider, provider_id, person_id) VALUES ('email', 'd@example.com', ?)").bind(p).run();
    const id = await request({ status: "accepted", person_id: p, title: "Mine" });
    await vote(id, p);
    await env.DB.prepare("INSERT INTO comments (request_id, person_id, body, created_at) VALUES (?, ?, 'hi', 1)").bind(id, p).run();
    const r = await call("/board/me/delete", { method: "POST", cookie: c });
    expect(r.status).toBe(303);
    expect(r.headers.get("set-cookie")).toContain("zb_s=;");
    expect(await one("SELECT name, email FROM people WHERE id = ?", p)).toEqual({ name: "deleted user", email: null });
    expect(await one("SELECT COUNT(*) AS n FROM identities")).toEqual({ n: 0 });
    expect(await one("SELECT COUNT(*) AS n FROM sessions")).toEqual({ n: 0 });
    // Signing in again would make a new person: the old votes must not count twice
    expect(await one("SELECT COUNT(*) AS n FROM votes")).toEqual({ n: 0 });
    expect(await one("SELECT seasoned_at, github_created_at, discord_joined_at, rank_role FROM people WHERE id = ?", p)).toEqual({ seasoned_at: null, github_created_at: null, discord_joined_at: null, rank_role: null });
    const t = await (await call(`/board/${id}`)).text();
    expect(t).toContain("Mine");
    expect(t).toContain("deleted user");
    expect((await call("/board/me", { cookie: c })).status).toBe(303);
  });
});

describe("a blocked person", () => {
  it("cannot delete the account to come back fresh", async () => {
    const [c, p] = await signedIn("spam");
    await env.DB.prepare("UPDATE people SET blocked = 1 WHERE id = ?").bind(p).run();
    expect((await call("/board/me/delete", { method: "POST", cookie: c })).status).toBe(403);
    expect(await one("SELECT deleted_at FROM people WHERE id = ?", p)).toEqual({ deleted_at: null });
  });
});
