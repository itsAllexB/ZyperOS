// Votes moved here from the old Discord and GitHub threads count at once,
// before their people sign in, and never twice
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, request, person, vote } from "./helpers.js";
import { requestById } from "../src/db.js";
import { applyInterest } from "../src/imports.js";

beforeEach(wipe);
const votes = async id => (await requestById(env.DB, id)).votes;
const waiting = (id, pid, v = 1) => env.DB.prepare("INSERT INTO pending_interest (request_id, provider, provider_id, vote) VALUES (?, 'discord', ?, ?)").bind(id, pid, v).run();

describe("waiting votes", () => {
  it("count before their people sign in; a follow alone is no vote", async () => {
    const id = await request({ status: "accepted" });
    await waiting(id, "111"); await waiting(id, "222"); await waiting(id, "333", 0);
    await vote(id, await person("sami"));
    expect(await votes(id)).toBe(3);
  });
  it("count once at sign-in, even for an account too new for its own votes", async () => {
    const id = await request({ status: "accepted" });
    await waiting(id, "111");
    const fresh = await person("newbie", { young: true });
    await applyInterest(env.DB, fresh, "discord", "111");
    expect(await votes(id)).toBe(1);
    // A vote of the new account's own still waits for it to season
    const other = await request({ status: "accepted" });
    await vote(other, fresh);
    expect(await votes(other)).toBe(0);
  });
  it("move with a merge", async () => {
    const from = await request({ status: "accepted" }), into = await request({ status: "accepted" });
    await waiting(from, "111"); await waiting(into, "111"); await waiting(from, "222");
    const { mergeInterest } = await import("../src/imports.js");
    await mergeInterest(env.DB, from, into);
    expect(await votes(into)).toBe(2);
    expect((await env.DB.prepare("SELECT COUNT(*) n FROM pending_interest WHERE request_id = ?").bind(from).first()).n).toBe(0);
  });
});
