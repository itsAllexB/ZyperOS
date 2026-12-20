// The Board has one timer, every 15 minutes (the account's plan limits how
// many): each tick tells #mod-log what has waited for review an hour, and the
// 09:00 UTC tick also runs the daily jobs
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, request } from "./helpers.js";
import worker from "../src/index.js";
beforeEach(wipe);
afterEach(() => vi.restoreAllMocks());
const E = () => ({ ...env, DISCORD_TOKEN: "b", DISCORD_REVIEW_ID: "MOD", ORIGIN: "https://zyperos.com" });
const tick = async (h, m) => { const waits = []; await worker.scheduled({ cron: "*/15 * * * *", scheduledTime: Date.UTC(2026, 11, 20, h, m) }, E(), { waitUntil: p => waits.push(p) }); await Promise.all(waits); };

describe("one timer", () => {
  it("a 10:15 tick tells what waits and runs no daily job; the 09:00 tick runs them", async () => {
    const posted = [];
    vi.spyOn(globalThis, "fetch").mockImplementation(async (url, init = {}) => { if (String(url).includes("/channels/MOD/messages")) posted.push(url); return Response.json([]); });
    const id = await request({ status: "new", title: "Waiting one" });
    await env.DB.prepare("UPDATE requests SET created_at = ? WHERE id = ?").bind(Date.now() - 2 * 3600000, id).run();
    await env.DB.prepare("INSERT INTO mcp_rate (k, n, until) VALUES ('old', 1, 1)").run();
    await tick(10, 15);
    expect(posted).toHaveLength(1);
    expect(await env.DB.prepare("SELECT COUNT(*) AS n FROM mcp_rate").first()).toEqual({ n: 1 });
    await tick(9, 0);
    expect(await env.DB.prepare("SELECT COUNT(*) AS n FROM mcp_rate").first()).toEqual({ n: 0 });
  });
});
