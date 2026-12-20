// Each rank's pixel mark beside its name: the Ranks list, the leaderboard
// and the profile
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, person } from "./helpers.js";
import { award } from "../src/bones.js";

beforeEach(wipe);
const mark = n => new RegExp(`<img class="rkm" src="/board/rank-${n}\\.svg\\?v=[0-9a-f]{10}"`);

describe("rank marks", () => {
  it("stand beside every rank in the Ranks list", async () => {
    const h = await (await call("/board/pack")).text();
    for (const n of ["pup", "barker", "fetcher", "tracker", "guard", "leader"]) expect(h).toMatch(mark(n));
  });
  it("stand beside the rank on the podium and in the list", async () => {
    await award(env, await person("ana"), "pr_merged", "pr:1", 60);
    const h = await (await call("/board/pack")).text();
    expect(h).toMatch(/class="step first"[^]*?<img class="rkm" src="\/board\/rank-barker\.svg/);
  });
  it("stand on your page beside your rank", async () => {
    const [c] = await signedIn("me");
    expect(await (await call("/board/me", { cookie: c })).text()).toMatch(mark("pup"));
  });
});
