// Your own handheld when it is not listed, and the board some handhelds need
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn } from "./helpers.js";

beforeEach(wipe);
const text = async r => (await r).text();
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
async function aged() { const [c, p] = await signedIn("sami"); await env.DB.prepare("UPDATE people SET created_at = 1 WHERE id = ?").bind(p).run(); return c; }
const post = (c, f) => call("/board/new", { method: "POST", cookie: c, form: { kind: "bug", title: "Black screen", found_on: "1.1.1", confirm: "new", ...f } });

describe("another handheld", () => {
  it("the form has a field to write it", async () => {
    const t = await text(call("/board/new?kind=bug"));
    expect(t).toContain('name="handheld_other"');
    expect(t).toContain("Which handheld?");
  });
  it("what they write is kept as the handheld", async () => {
    const c = await aged();
    const r = await post(c, { handheld: "Another handheld", handheld_other: "  Anbernic RG35XX SP " });
    const id = r.headers.get("location").match(/\/board\/(\d+)/)[1];
    expect(await one("SELECT handheld FROM requests WHERE id = ?", id)).toEqual({ handheld: "Anbernic RG35XX SP" });
  });
  it("a bug on another handheld with nothing written is asked again", async () => {
    const c = await aged();
    const r = await post(c, { handheld: "Another handheld", handheld_other: " " });
    expect(r.status).toBe(400);
    expect(await r.text()).toContain("Write which handheld");
  });
});

describe("the board", () => {
  it("the form lists the Installer's boards, grouped, for the handhelds that have them", async () => {
    const t = await text(call("/board/new?kind=bug"));
    expect(t).toContain('name="board"');
    expect(t).toContain('<optgroup label="Most common">');
    expect(t).toContain("R36S-V21");
    expect(t).toContain("HL-R46H-V22");
    expect(t).toContain('<optgroup label="Clone boards">');
    expect(t).toMatch(/<option data-boards[^>]*>R36S<\/option>/);
  });
  it("is kept for the R36S, shown on the request, and dropped for other handhelds", async () => {
    const c = await aged();
    const r = await post(c, { handheld: "R36S", board: "R36S-V21" });
    const id = r.headers.get("location").match(/\/board\/(\d+)/)[1];
    expect(await one("SELECT board FROM requests WHERE id = ?", id)).toEqual({ board: "R36S-V21" });
    expect(await text(call(`/board/${id}`, { cookie: c }))).toContain("R36S · R36S-V21");
    const r2 = await post(c, { handheld: "GKD Pixel 2", board: "R36S-V21", title: "Other thing entirely" });
    const id2 = r2.headers.get("location").match(/\/board\/(\d+)/)[1];
    expect(await one("SELECT board FROM requests WHERE id = ?", id2)).toEqual({ board: null });
  });
  it("Not sure and a made-up board keep no board", async () => {
    const c = await aged();
    for (const b of ["Not sure", "R99-FAKE"]) {
      const r = await post(c, { handheld: "R36S", board: b, title: "Thing " + b });
      const id = r.headers.get("location").match(/\/board\/(\d+)/)[1];
      expect(await one("SELECT board FROM requests WHERE id = ?", id)).toEqual({ board: null });
    }
  });
});

describe("a maintainer's edit", () => {
  it("keeps a typed handheld and a board as they were", async () => {
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const id = (await env.DB.prepare("INSERT INTO requests (kind, title, body, status, handheld, board, created_at, updated_at) VALUES ('bug', 't', '', 'accepted', 'Anbernic RG35XX SP', NULL, 1, 1) RETURNING id").first()).id;
    const form = await text(call(`/board/${id}/edit`, { cookie: m }));
    expect(form).toMatch(/<option selected>Anbernic RG35XX SP<\/option>/);
    await call(`/board/${id}/edit`, { method: "POST", cookie: m, form: { title: "t", body: "", kind: "bug", handheld: "Anbernic RG35XX SP" } });
    expect(await one("SELECT handheld FROM requests WHERE id = ?", id)).toEqual({ handheld: "Anbernic RG35XX SP" });
    await call(`/board/${id}/edit`, { method: "POST", cookie: m, form: { title: "t", body: "", kind: "bug", handheld: "R36S", board: "R36S-V22" } });
    expect(await one("SELECT handheld, board FROM requests WHERE id = ?", id)).toEqual({ handheld: "R36S", board: "R36S-V22" });
  });
});
