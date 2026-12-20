// Help from before the Board, from the release notes: each credit counts as
// the Board counts that help today, in the season of its release, and shows on
// the All time board before its person signs in
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import worker from "../src/index.js";
import { wipe, call, signedIn, person } from "./helpers.js";
import { givePast } from "../src/founding.js";
import { rankFor, RANKS } from "../src/bones.js";

beforeEach(wipe);
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
const send = (items, token = "imp") => worker.fetch(new Request("https://zyperos.com/board/admin/past", { method: "POST", body: JSON.stringify(items),
  headers: { Authorization: "Bearer " + token, "content-type": "application/json" } }), { ...env, ORIGIN: "https://zyperos.com", IMPORT_TOKEN: "imp" }, { waitUntil() {} });
const moro = (n, kind = "bug", release = "1.1.1") => Array.from({ length: n }, (_, i) => ({ name: "moroboshi69", provider: "discord", provider_id: "694646280005353523", release, kind, item: `Item ${kind} ${i}` }));

describe("past credits", () => {
  it("need the token", async () => {
    expect((await send(moro(1), "no")).status).toBe(401);
    expect(await (await send(moro(2))).json()).toEqual({ saved: 2 });
  });
  it("become bones at sign-in, in their release's season, once, and lift the rank", async () => {
    await send([...moro(18), ...moro(2, "idea", "1.1.0")]);
    const p = await person("moro", { young: true });
    await givePast(env, null, p, "discord", "694646280005353523");
    await givePast(env, null, p, "discord", "694646280005353523");
    // 18 bugs x (10 + 20) + 2 ideas x (10 + 40), past the daily caps and the new account's wait
    expect((await one("SELECT SUM(amount) AS n FROM bones WHERE person_id = ? AND status = 'ok'", p)).n).toBe(640);
    expect((await one("SELECT COUNT(*) AS n FROM bones WHERE person_id = ? AND season IS NULL", p)).n).toBe(0);
    expect((await one("SELECT COUNT(DISTINCT season) AS n FROM bones WHERE person_id = ?", p)).n).toBe(2);
    expect(RANKS[await rankFor(env.DB, p)].name).toBe("Tracker");
  });
  it("show on All time before their person signs in, not this season, and once after", async () => {
    await send(moro(3));
    expect(await (await call("/board/pack?tab=all")).text()).toContain("moroboshi69");
    expect(await (await call("/board/pack")).text()).not.toContain("moroboshi69");
    const p = await person("moro");
    await givePast(env, null, p, "discord", "694646280005353523");
    const h = await (await call("/board/pack?tab=all")).text();
    expect(h).toContain('href="/board/u/' + p + '"');
    expect(h).not.toContain("moroboshi69");
  });
});

describe("past credits on your page", () => {
  it("name the item and its release, never a missing number", async () => {
    await send([{ name: "moroboshi69", provider: "discord", provider_id: "694646280005353523", release: "1.1.1", kind: "bug", item: "Rename on arcade sets" },
      { name: "moroboshi69", provider: "discord", provider_id: "694646280005353523", release: "1.1.0", kind: "idea", item: "Favorites First" }]);
    const [c, p] = await signedIn("moro");
    await givePast(env, null, p, "discord", "694646280005353523");
    const h = await (await call("/board/me", { cookie: c })).text();
    expect(h).not.toContain("#undefined");
    expect(h).toContain("You reported &quot;Rename on arcade sets&quot; (1.1.1 release notes)");
    expect(h).toContain("&quot;Rename on arcade sets&quot; was fixed in 1.1.1");
    expect(h).toContain("&quot;Favorites First&quot; shipped in 1.1.0");
  });
});
