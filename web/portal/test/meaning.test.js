// Similar by meaning: titles and texts become vectors (Workers AI); the
// nearest items come back with a match percentage. Stand-ins here.
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request } from "./helpers.js";
import { findSimilar, indexRequest, indexMissing } from "../src/meaning.js";

// A tiny "model": words with the same meaning share an axis
const AXES = [["black", "dark", "blank", "nothing"], ["screen", "display"], ["sleep", "wake", "suspend"], ["wifi", "wi-fi", "network"], ["sound", "audio"]];
function vec(text) {
  const t = text.toLowerCase();
  const v = AXES.map(ws => ws.some(w => t.includes(w)) ? 1 : 0);
  const n = Math.hypot(...v) || 1;
  return v.map(x => x / n);
}
function fakes() {
  const store = new Map();
  return {
    AI: { run: async (model, { text }) => { expect(model).toBe("@cf/baai/bge-m3"); return { data: text.map(vec) }; } },
    VECTORIZE: {
      upsert: async items => { for (const i of items) store.set(i.id, i.values); return { count: items.length }; },
      query: async (q, { topK }) => ({ matches: [...store.entries()].map(([id, v]) => ({ id, score: v.reduce((s, x, i) => s + x * q[i], 0) })).sort((a, b) => b.score - a.score).slice(0, topK) }),
    },
    store,
  };
}
beforeEach(wipe);

describe("meaning", () => {
  it("finds an item with other words, with its match percentage", async () => {
    const f = fakes(), E = { ...env, ...f };
    const a = await request({ status: "accepted", title: "Display does not wake up after suspend" });
    const b = await request({ status: "accepted", title: "No audio in ports" });
    await indexRequest(E, a); await indexRequest(E, b);
    const got = await findSimilar(E, "Screen stays black after sleep", "", {});
    expect(got[0].id).toBe(a);
    expect(got[0].match).toBeGreaterThanOrEqual(70);
    expect(got.map(g => g.id)).not.toContain(b);
  });
  it("shows only what the person may see", async () => {
    const f = fakes(), E = { ...env, ...f };
    const h = await request({ status: "hidden", title: "Display does not wake up" });
    await indexRequest(E, h);
    expect(await findSimilar(E, "Screen black after sleep", "", {})).toEqual([]);
  });
  it("without the AI it falls back to the word match", async () => {
    const a = await request({ status: "accepted", title: "Wi-Fi drops after sleep" });
    const got = await findSimilar({ ...env, AI: undefined, VECTORIZE: undefined }, "Wi-Fi drops after sleep", "", {});
    expect(got[0].id).toBe(a);
    expect(got[0].match).toBe(undefined);
  });
  it("a new post is indexed, and the daily job indexes what is missing", async () => {
    const f = fakes();
    const [c] = await signedIn("joshua");
    await call("/board/new", { method: "POST", cookie: c, envOver: f, form: { kind: "idea", title: "Rewind in every core", body: "Hold L2.", handheld: "R36S", confirm: "new" } });
    expect(f.store.size).toBe(1);
    await request({ status: "accepted", title: "Old one" });
    await indexMissing({ ...env, ...f });
    expect(f.store.size).toBe(2);
  });
  it("the Send page shows the match", async () => {
    const f = fakes(), E = { ...env, ...f };
    const a = await request({ status: "accepted", kind: "bug", title: "Display does not wake up after suspend" });
    await indexRequest(E, a);
    const [c] = await signedIn("joshua");
    const h = await (await call("/board/new", { method: "POST", cookie: c, envOver: f, form: { kind: "bug", title: "Screen stays black after sleep", body: "", handheld: "R36S", found_on: "1.1.1" } })).text();
    expect(h).toMatch(/\d+% like yours/);
  });
});
