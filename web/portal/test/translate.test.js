// Posts and comments in any language: the AI's English is kept as the text,
// the words as written beside it. A stand-in model here.
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, request, person, signedIn } from "./helpers.js";
import { toEnglish, translateRequest, translateComment, translatePending, MODEL } from "../src/translate.js";

beforeEach(wipe);
// Answers as Workers AI does: an object, or a string (sometimes in a code fence)
const model = answer => ({ calls: [], async run(m, input) { expect(m).toBe(MODEL); this.calls.push(JSON.parse(input.messages[1].content)); return { response: answer(JSON.parse(input.messages[1].content)) }; } });
const PT = { lang: "pt", title: "No sound on the speaker", body: "The speaker only works with headphones.\nI set zy_audio=HP." };
const comment = async (id, body) => { const pid = await person("vieira");
  return (await env.DB.prepare("INSERT INTO comments (request_id, person_id, body, created_at) VALUES (?, ?, ?, ?) RETURNING id").bind(id, pid, body, Date.now()).first()).id; };

describe("translate", () => {
  it("keeps a Portuguese item in English, with its words as written beside it", async () => {
    const id = await request({ status: "accepted", title: "Sem som no alto-falante", body: "O alto-falante só funciona com fone.\nColoquei zy_audio=HP." });
    const AI = model(() => PT);
    expect(await translateRequest({ ...env, AI }, id)).toBe(true);
    const r = await env.DB.prepare("SELECT title, body, lang, orig_title, orig_body FROM requests WHERE id = ?").bind(id).first();
    expect(r).toEqual({ title: PT.title, body: PT.body, lang: "pt", orig_title: "Sem som no alto-falante", orig_body: "O alto-falante só funciona com fone.\nColoquei zy_audio=HP." });
    const t = await (await call(`/board/${id}`)).text();
    expect(t).toContain("The speaker only works with headphones.");
    expect(t).toMatch(/<details class="orig"><summary>Translated from Portuguese<\/summary><p class="body"><b>Sem som no alto-falante<\/b>/);
    // Read once: the next run asks nothing
    await translateRequest({ ...env, AI }, id);
    expect(AI.calls.length).toBe(1);
  });
  it("leaves English as written and marks it read", async () => {
    const id = await request({ status: "accepted", title: "Wifi drops after sleep", body: "It comes back after a reboot." });
    await translateRequest({ ...env, AI: model(() => ({ lang: "en" })) }, id);
    const r = await env.DB.prepare("SELECT title, lang, orig_title FROM requests WHERE id = ?").bind(id).first();
    expect(r).toEqual({ title: "Wifi drops after sleep", lang: "en", orig_title: null });
    expect(await (await call(`/board/${id}`)).text()).not.toContain('class="orig"');
  });
  it("translates a comment, and shows its original under it", async () => {
    const id = await request({ status: "accepted" });
    const cid = await comment(id, "Funcionou, mas agora o fone não toca.\r\nSó o alto-falante.");
    await translateComment({ ...env, AI: model(() => JSON.stringify({ lang: "pt", title: "", body: "It worked, but now the headphones do not play.\nOnly the speaker." })) }, cid);
    const c = await env.DB.prepare("SELECT body, lang, orig_body FROM comments WHERE id = ?").bind(cid).first();
    expect(c.body).toBe("It worked, but now the headphones do not play.\nOnly the speaker.");
    expect(c.lang).toBe("pt");
    expect(c.orig_body).toContain("Funcionou");
    const t = await (await call(`/board/${id}`)).text();
    expect(t).toMatch(/<p>It worked, but now the headphones do not play\.\nOnly the speaker\.<\/p><details class="orig"><summary>Translated from Portuguese<\/summary><p>Funcionou/);
  });
  it("reads a JSON answer in a code fence", async () => {
    const e = await toEnglish({ AI: model(() => "```json\n" + JSON.stringify({ lang: "es", title: "L2 does not work", body: "Not in PSX." }) + "\n```") }, { title: "L2 no funciona", body: "No en PSX." });
    expect(e).toEqual({ lang: "es", title: "L2 does not work", body: "Not in PSX." });
  });
  it("an answer it cannot read keeps the text and is not asked again", async () => {
    const id = await request({ status: "accepted", title: "Título", body: "Texto" });
    for (const bad of ["not json", { lang: "Portuguese" }, { lang: "pt", title: "", body: "" }]) {
      await env.DB.prepare("UPDATE requests SET lang = NULL WHERE id = ?").bind(id).run();
      await translateRequest({ ...env, AI: model(() => bad) }, id);
      expect(await env.DB.prepare("SELECT title, lang FROM requests WHERE id = ?").bind(id).first()).toEqual({ title: "Título", lang: "?" });
    }
  });
  it("without the AI, or when it fails, the text waits for the next try", async () => {
    const id = await request({ status: "accepted", title: "Título" });
    expect(await translateRequest({ ...env, AI: undefined }, id)).toBe(false);
    expect(await translateRequest({ ...env, AI: { run: async () => { throw new Error("down"); } } }, id)).toBe(false);
    expect((await env.DB.prepare("SELECT lang FROM requests WHERE id = ?").bind(id).first()).lang).toBe(null);
  });
  it("does not overwrite a text someone changed while the AI read it", async () => {
    const id = await request({ status: "accepted", title: "Título", body: "Texto" });
    const AI = { run: async () => { await env.DB.prepare("UPDATE requests SET title = 'Edited title' WHERE id = ?").bind(id).run(); return { response: { lang: "pt", title: "Title", body: "Text" } }; } };
    expect(await translateRequest({ ...env, AI }, id)).toBe(false);
    expect((await env.DB.prepare("SELECT title FROM requests WHERE id = ?").bind(id).first()).title).toBe("Edited title");
  });
  it("the timer reads what is left, items and comments, not hidden comments", async () => {
    const a = await request({ status: "accepted", title: "Um" }), b = await request({ status: "new", title: "Two" });
    const c1 = await comment(a, "Olá"), c2 = await comment(a, "Escondido");
    await env.DB.prepare("UPDATE comments SET hidden = 1 WHERE id = ?").bind(c2).run();
    const AI = model(x => /Um|Olá/.test(x.title + x.body) ? { lang: "pt", title: x.title ? "One" : "", body: x.body ? "Hello" : "" } : { lang: "en" });
    await translatePending({ ...env, AI });
    const rows = (await env.DB.prepare("SELECT id, title, lang FROM requests ORDER BY id").all()).results;
    expect(rows).toEqual([{ id: a, title: "One", lang: "pt" }, { id: b, title: "Two", lang: "en" }]);
    expect((await env.DB.prepare("SELECT lang FROM comments WHERE id = ?").bind(c1).first()).lang).toBe("pt");
    expect((await env.DB.prepare("SELECT lang FROM comments WHERE id = ?").bind(c2).first()).lang).toBe(null);
  });
  it("a maintainer's edit drops the old original, and the new text is read again", async () => {
    const id = await request({ status: "accepted", title: "Título ruim", body: "Texto ruim" });
    await translateRequest({ ...env, AI: model(() => ({ lang: "pt", title: "Bad title", body: "Bad text" })) }, id);
    const [c] = await signedIn("tarik", { github: "tarikbc", maint: true });
    await call(`/board/${id}/edit`, { method: "POST", cookie: c, form: { title: "Clean title", body: "Clean text", kind: "idea", handheld: "Every handheld" } });
    expect(await env.DB.prepare("SELECT title, lang, orig_title, orig_body FROM requests WHERE id = ?").bind(id).first())
      .toEqual({ title: "Clean title", lang: null, orig_title: null, orig_body: null });
    expect(await (await call(`/board/${id}`)).text()).not.toContain("Título ruim");
  });
  it("a translation is never longer than typed text may be", async () => {
    const long = "x".repeat(9000);
    const e = await toEnglish({ AI: model(() => ({ lang: "pt", title: long, body: long })) }, { title: "Um", body: "Dois" });
    expect(e.title.length).toBeLessThanOrEqual(120);
    expect(e.body.length).toBeLessThanOrEqual(5000);
  });
  it("the post form says any language works", async () => {
    const t = await (await call("/board/new?kind=bug")).text();
    expect(t).toContain("Write in any language");
    expect(t).not.toContain("Please write in English");
  });
});
