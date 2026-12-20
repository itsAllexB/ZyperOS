// The steps an item went through show in its Activity, in time order
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, request } from "./helpers.js";
import { setStatus, addEvent } from "../src/db.js";

beforeEach(wipe);
const text = async r => (await r).text();
const tip = (t, k) => (t.match(new RegExp(`<div class="tip" role="tooltip" id="tip-${k}">([\\s\\S]*?)</div>`)) || [])[1] || "";

describe("the steps in the Activity", () => {
  it("shows every step in the open, in time order", async () => {
    const id = await request();
    await addEvent(env.DB, id, "Sami posted it");
    await setStatus(env.DB, id, "accepted", "Tarik accepted it");
    await addEvent(env.DB, id, "Kai asked for your logs");
    await setStatus(env.DB, id, "progress", "Kai is working on it");
    const t = await text(call(`/board/${id}`));
    expect(t).not.toContain('role="tooltip"');
    const order = ["Sami posted it", "Tarik accepted it", "Kai asked for your logs", "Kai is working on it"].map(x => t.indexOf(x));
    expect(order.every(i => i > 0)).toBe(true);
    expect([...order].sort((x, y) => x - y)).toEqual(order);
  });
  it("a closed request says why, and keeps its steps", async () => {
    const id = await request({ status: "accepted" });
    await setStatus(env.DB, id, "closed", "Closed: not a bug", { close_reason: "not a bug" });
    const t = await text(call(`/board/${id}`));
    expect(t).toMatch(/<p class="closed">/);
    expect(t).toMatch(/<ol class="stream">[\s\S]*Closed: not a bug/);
  });
});

describe("contrast", () => {
  it("fields have a 3:1 edge, lime fills an accent-ink edge, the path separator the dim text color", async () => {
    const css = await text(call("/board/board.css"));
    expect(css).toContain("--field-edge: color-mix(in srgb, var(--text-dim) 75%, var(--ground));");
    expect(css).toMatch(/input, select, textarea \{[^}]*border-color: var\(--field-edge\)/);
    expect(css).toContain(".btn.pri { background: var(--accent); color: var(--on-accent); border-color: var(--accent-ink); }");
    expect(css).toContain(".bbar .crumb { color: var(--text-dim);");
  });
});
