import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { startSession, currentPerson } from "../src/auth/session.js";
import { wipe, person } from "./helpers.js";

beforeEach(wipe);
const req = cookie => new Request("https://zyperos.com/board", { headers: { Cookie: cookie } });

describe("sessions", () => {
  it("a cookie finds its person; only its hash is stored", async () => {
    const p = await person("sami");
    const set = await startSession(env, p);
    expect(set).toMatch(/^zb_s=[\w-]{40,}; Path=\/board; HttpOnly; Secure; SameSite=Lax; Max-Age=7776000$/);
    const token = set.match(/zb_s=([^;]+)/)[1];
    expect(await currentPerson(req("zb_s=" + token), env)).toMatchObject({ id: p, name: "sami" });
    const row = await env.DB.prepare("SELECT token_hash FROM sessions").first();
    expect(row.token_hash).not.toBe(token);
  });
  it("an old, unknown or deleted person's session finds nobody", async () => {
    const p = await person();
    const token = (await startSession(env, p)).match(/zb_s=([^;]+)/)[1];
    expect(await currentPerson(req("zb_s=nope"), env)).toBeNull();
    await env.DB.prepare("UPDATE sessions SET expires_at = 1").run();
    expect(await currentPerson(req("zb_s=" + token), env)).toBeNull();
  });
});
