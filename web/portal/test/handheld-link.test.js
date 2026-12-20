// "Report a bug" on the handheld: its QR code opens the Board's form already
// filled with what the handheld knows: which it is, its version, its board
// (as ZyperOS Installer wrote it on the card) and its Last Restart code
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn } from "./helpers.js";

beforeEach(wipe);
const text = async r => (await r).text();
const form = q => text(call("/board/new?kind=bug&from=hh&" + q));
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();

describe("the form from the handheld's QR code", () => {
  it("picks the handheld, version and exact board, and shows what came from the handheld", async () => {
    const t = await form("hh=r36s&v=1.1.1&b=v12-panel4&rs=" + encodeURIComponent("K1W · 0.6 s"));
    expect(t).toMatch(/<option data-boards selected>R36S<\/option>/);
    expect(t).toMatch(/<option selected>1\.1\.1<\/option>/);
    expect(t).toMatch(/<option selected>R36S-V12 · panel 4<\/option>/);
    expect(t).toContain("Filled in from your handheld");
    expect(t).toContain('<input type="hidden" name="restart" value="K1W · 0.6 s">');
    expect(t).toContain("Last Restart K1W · 0.6 s");
  });
  it("a clone's id names its board; a panel shared by several boards lists them first, none picked", async () => {
    expect(await form("hh=r36s&v=1.1.1&c=v1p3a")).toMatch(/<option selected>R36S-V12 Variant 1 · Panel 3 A<\/option>/);
    const t = await form("hh=r36s&v=1.1.1&p=4");
    const g = t.match(/<optgroup label="Boards with panel 4">([\s\S]*?)<\/optgroup>/);
    expect(g && [...g[1].matchAll(/<option>([^<]+)<\/option>/g)].map(m => m[1])).toEqual(["R36S-V12 · panel 4", "R36S-V21 2537 or 2547", "HL-R36H-V20", "RK3326-D3", "Panel 4"]);
  });
  it("a test build's version is offered as it is; anything else is left out", async () => {
    expect(await form("hh=pixel2&v=1.1.2-r36sfeat.1")).toMatch(/<option selected>1\.1\.2-r36sfeat\.1<\/option>/);
    const bad = await form("hh=pixel2&v=" + encodeURIComponent("<b>1</b>") + "&rs=" + encodeURIComponent("<script>"));
    expect(bad).not.toContain("<b>1</b>");
    expect(bad).not.toContain('name="restart" value="<');
    expect(bad).toMatch(/<option selected>GKD Pixel 2<\/option>/);
  });
  it("keeps the Last Restart code and a test build's version on the request", async () => {
    const [c] = await signedIn("sami");
    const r = await call("/board/new", { method: "POST", cookie: c, form: { kind: "bug", title: "Froze in a game", handheld: "GKD Pixel 2", found_on: "1.1.2-r36sfeat.1", restart: "H1W · 312.4 s", confirm: "new" } });
    const id = Number(r.headers.get("location").match(/\/board\/(\d+)/)[1]);
    expect(await one("SELECT found_on, restart FROM requests WHERE id = ?", id)).toEqual({ found_on: "1.1.2-r36sfeat.1", restart: "H1W · 312.4 s" });
    expect(await text(call(`/board/${id}`, { cookie: c }))).toContain("Last Restart H1W · 312.4 s");
  });
  it("refuses a restart code or a version that is not one", async () => {
    const [c] = await signedIn("sami");
    const r = await call("/board/new", { method: "POST", cookie: c, form: { kind: "bug", title: "Froze in a game", handheld: "GKD Pixel 2", found_on: "1.1.1", restart: "x".repeat(40), confirm: "new" } });
    const id = Number(r.headers.get("location").match(/\/board\/(\d+)/)[1]);
    expect((await one("SELECT restart FROM requests WHERE id = ?", id)).restart).toBe(null);
    expect((await call("/board/new", { method: "POST", cookie: c, form: { kind: "bug", title: "Froze again", handheld: "GKD Pixel 2", found_on: "<b>x</b>", confirm: "new" } })).status).toBe(400);
  });
});

describe("signing in at Send", () => {
  it("comes back to the same filled-in form, with only the link's own keys", async () => {
    const r = await call("/board/new", { method: "POST", form: { kind: "bug", title: "x", hhq: "from=hh&hh=r36s&v=1.1.1&rs=K1W&evil=1" } });
    const ret = decodeURIComponent(r.headers.get("location").split("return=")[1]);
    expect(ret).toBe("/board/new?kind=bug&from=hh&hh=r36s&v=1.1.1&rs=K1W");
  });
});

describe("the short link a QR code carries", () => {
  it("/board/r?h=&v=&b=&r= opens the same filled-in form, its keys checked", async () => {
    const r = await call("/board/r?h=r36s&v=1.1.2-rc.3&b=v21&r=K1W&t=abc&evil=1");
    expect(r.status).toBe(302);
    expect(r.headers.get("location")).toBe("/board/new?kind=bug&from=hh&hh=r36s&v=1.1.2-rc.3&b=v21&rs=K1W&t=abc");
  });
  it("is short enough for a small QR code: under 62 characters with a board and a restart code", () => {
    expect("https://zyperos.com/board/r?h=r36s&v=1.1.2-rc.3&b=v21&r=K1W".length).toBeLessThanOrEqual(62);
  });
});
