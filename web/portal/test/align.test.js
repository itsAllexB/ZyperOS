// Alignment: the bug form's handheld part is one grid of cells on fixed rows,
// so a label in the left column lines up with the one on its right
import { describe, it, expect, beforeEach } from "vitest";
import { wipe, call } from "./helpers.js";

beforeEach(wipe);
const cells = t => [...t.match(/<div class="pair">([\s\S]*?)<\/div><!-- \/pair -->/)[1].matchAll(/<div class="field (cell-[a-z]+)/g)].map(m => m[1]);

describe("the handheld part of the form", () => {
  it("is five cells for a bug: handheld, version, its name, its board, how installed", async () => {
    expect(cells(await (await call("/board/new?kind=bug")).text())).toEqual(["cell-hh", "cell-ver", "cell-other", "cell-board", "cell-inst"]);
  });
  it("is two cells for an idea: handheld and its name", async () => {
    expect(cells(await (await call("/board/new?kind=idea")).text())).toEqual(["cell-hh", "cell-other"]);
  });
  it("places the cells on rows in the style sheet, and plain links only get the link hover", async () => {
    const css = await (await call("/board/board.css")).text();
    for (const c of [".cell-hh", ".cell-ver", ".cell-other", ".cell-board", ".cell-inst"]) expect(css).toContain(c + " {");
    expect(css).toContain("main a:not([class]):hover");
    expect(css).not.toContain("main a:not(.btn):not(.tile)");
  });
});

describe("boxes that open", () => {
  it("show a chevron that turns when open, and Ask the reporter is the same box as the logs help", async () => {
    const css = await (await call("/board/board.css")).text();
    expect(css).toContain(".how > summary::after");
    expect(css).toContain(".how[open] > summary::after");
    expect(css).toMatch(/\.box \.btns \.btn \{[^}]*white-space: nowrap/);
    const { signedIn, request } = await import("./helpers.js");
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const id = await request({ status: "accepted", kind: "bug" });
    expect(await (await call(`/board/${id}`, { cookie: m })).text()).toContain('<details class="askform how">');
  });
});

describe("checkboxes", () => {
  it("are small boxes, not text fields, and their edge meets 3:1", async () => {
    const css = await (await call("/board/board.css")).text();
    expect(css).toMatch(/input\[type=checkbox\] \{[^}]*width: 18px; height: 18px;[^}]*border: 2px solid var\(--field-edge\)/);
    expect(css).toContain("border: 2px solid var(--field-edge); background: none; padding: 0; cursor: pointer; }");
  });
});

describe("the edit page", () => {
  it("uses the post form's fields: Kind, Handheld and Board on one row, Save at the right of the foot", async () => {
    const { signedIn, request } = await import("./helpers.js");
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const id = await request({ status: "accepted", kind: "bug", handheld: "R36S" });
    const t = await (await call(`/board/${id}/edit`, { cookie: m })).text();
    const trio = t.match(/<div class="trio">([\s\S]*?)<\/div><!-- \/trio -->/);
    expect(trio && [...trio[1].matchAll(/<label for="(\w+)"/g)].map(x => x[1])).toEqual(["kind", "handheld", "board"]);
    expect(t).toMatch(/<div class="formfoot"><a class="back" href="\/board\/\d+">Cancel<\/a><button class="btn pri" type="submit">Save<\/button><\/div>/);
  });
});
