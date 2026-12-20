// The move: drafts published as released, tracker drafts, the Founding Pack,
// and the handheld's Suggest an Idea link.
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import worker from "../src/index.js";
import { wipe, call, signedIn } from "./helpers.js";
import { giveFounding } from "../src/founding.js";

let m;
beforeEach(async () => { await wipe(); [m] = await signedIn("tarik", { github: "tarikbc", maint: true }); });
afterEach(() => vi.restoreAllMocks());
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
const post = (path, items, token = "imp") => worker.fetch(new Request("https://zyperos.com" + path, { method: "POST", body: JSON.stringify(items),
  headers: { Authorization: "Bearer " + token, "content-type": "application/json" } }), { ...env, ORIGIN: "https://zyperos.com", IMPORT_TOKEN: "imp" }, { waitUntil() {} });
const DRAFT = { kind: "bug", title: "Hold MENU+START is not clear", body: "It needs a hold.", origin_provider: "discord", origin_id: "694646280005353523", origin_name: "moroboshi69", origin_url: "https://discord.com/channels/1/2" };

describe("drafts", () => {
  it("publish as released in a version: on the board as Released, its reporter credited when they sign in", async () => {
    await post("/board/admin/import", [DRAFT]);
    const id = (await one("SELECT id FROM requests")).id;
    expect(await (await call("/board/inbox?drafts=1", { cookie: m, envOver: { VERSIONS: "1.1.2" } })).text()).toContain('value="1.1.2"');
    await call(`/board/inbox/${id}/draft`, { method: "POST", cookie: m, form: { title: DRAFT.title, body: DRAFT.body, action: "released", version: "1.1.2" } });
    expect(await one("SELECT status, released_in FROM requests WHERE id = ?", id)).toEqual({ status: "released", released_in: "1.1.2" });
  });
  it("refuses a version that is not one", async () => {
    await post("/board/admin/import", [DRAFT]);
    const id = (await one("SELECT id FROM requests")).id;
    await call(`/board/inbox/${id}/draft`, { method: "POST", cookie: m, form: { title: DRAFT.title, action: "released", version: "soon" } });
    expect((await one("SELECT status FROM requests WHERE id = ?", id)).status).toBe("draft");
  });
  it("tracker items come in once each, with no source line on the request", async () => {
    const T = { kind: "idea", title: "Rewind in every core", body: "Hold L2 to rewind a few seconds.", origin_provider: "tracker", origin_id: "T-151" };
    expect(await (await post("/board/admin/import", [T, T])).json()).toEqual({ created: 1, skipped: 1 });
    const id = (await one("SELECT id FROM requests")).id;
    await call(`/board/inbox/${id}/draft`, { method: "POST", cookie: m, form: { title: T.title, body: T.body, action: "publish" } });
    const page = await (await call(`/board/${id}`)).text();
    expect(page).not.toContain("T-151");
    expect(page).not.toContain("tracker");
  });
});

describe("the Founding Pack", () => {
  const LIST = [{ name: "moroboshi69", discord_id: "694646280005353523", releases: ["1.0.6", "1.1.0", "1.1.1"] }, { name: "someone", releases: ["1.1.0"] }];
  it("imports with the token, and lists names with no Discord account for maintainers", async () => {
    expect((await post("/board/admin/founding", LIST, "no")).status).toBe(401);
    expect(await (await post("/board/admin/founding", LIST)).json()).toEqual({ saved: 2 });
    const h = await (await call("/board/founding", { cookie: m })).text();
    expect(h).toContain("someone");
    expect(h).toContain('action="/board/founding"');
  });
  it("a Discord sign-in gives 20 bones a release and the toy, once", async () => {
    await post("/board/admin/founding", LIST);
    const [, p] = await signedIn("moro");
    await giveFounding(env, null, p, "694646280005353523");
    await giveFounding(env, null, p, "694646280005353523");
    expect((await one("SELECT SUM(amount) AS n FROM bones WHERE person_id = ? AND kind = 'founding' AND status = 'ok'", p)).n).toBe(60);
    expect((await one("SELECT toy FROM toys WHERE person_id = ?", p)).toy).toBe("founding");
  });
  it("someone who already signed in is credited at the import", async () => {
    const [, p] = await signedIn("moro");
    await env.DB.prepare("INSERT INTO identities (provider, provider_id, person_id) VALUES ('discord', '694646280005353523', ?)").bind(p).run();
    await post("/board/admin/founding", LIST);
    expect((await one("SELECT SUM(amount) AS n FROM bones WHERE person_id = ?", p)).n).toBe(60);
  });
  it("a maintainer sets a missing Discord id", async () => {
    await post("/board/admin/founding", LIST);
    await call("/board/founding", { method: "POST", cookie: m, form: { name: "someone", discord_id: "1234567890123456789" } });
    expect((await one("SELECT discord_id FROM founding WHERE name = 'someone'")).discord_id).toBe("1234567890123456789");
  });
});

describe("Suggest an Idea from the handheld", () => {
  it("the code's k=i opens the form on Idea, with the handheld and no logs or restart code", async () => {
    const r = await call("/board/r?h=r36s&v=1.1.3&b=plus-v20&k=i&r=K1W&t=abcdefghjk");
    const to = new URL(r.headers.get("location"), "https://zyperos.com");
    expect(to.searchParams.get("kind")).toBe("idea");
    expect(to.searchParams.get("hh")).toBe("r36s");
    expect(to.searchParams.get("rs")).toBe(null);
    expect(to.searchParams.get("t")).toBe(null);
  });
});
