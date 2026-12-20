// The board's pack card: who leads this season, your place, and the way in
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, person } from "./helpers.js";
import { award } from "../src/bones.js";

beforeEach(wipe);
const card = h => (h.match(/<a class="packcard"[^]*?<\/a>/) || [""])[0];

describe("the pack card on the board", () => {
  it("names the leader and links to the pack", async () => {
    await award(env, await person("fededonna"), "pr_merged", "a1", 185);
    await award(env, await person("moroboshi69"), "pr_merged", "r1", 140);
    const c = card(await (await call("/board")).text());
    expect(c).toContain('href="/board/pack"');
    expect(c).toContain("fededonna leads with 185 bones");
    expect(c).not.toContain("pcyou");
  });
  it("shows your place when you are signed in", async () => {
    await award(env, await person("fededonna"), "pr_merged", "a1", 185);
    const [ck, me] = await signedIn("me");
    await award(env, me, "bug_ok", "r2", 20);
    expect(card(await (await call("/board", { cookie: ck })).text())).toContain("#2, 166 to pass fededonna");
    await award(env, me, "pr_merged", "r3", 200);
    expect(card(await (await call("/board", { cookie: ck })).text())).toContain("You lead");
  });
  it("invites the first bones when nobody has any", async () => {
    expect(card(await (await call("/board")).text())).toContain("Nobody leads yet");
  });
});
