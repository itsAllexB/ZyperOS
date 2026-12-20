// What the Discord threads showed developers ask again and again. A developer
// working on a request (or a maintainer) ticks what is missing; the reporter
// and those who voted hear it, the request shows "Waiting for an answer", and
// the reporter's next comment or log file answers it. One reminder after 7 days.
import { html, redirect, done } from "./http.js";
import { now, requestById, addEvent } from "./db.js";
import { currentPerson } from "./auth/session.js";
import { notify } from "./notify.js";
import { readsLogs } from "./media.js";
import { notFound } from "./pages/layout.js";

export const NEEDS = {
  logs: { ask: "your logs", label: "Your logs", how: "The Logs part of this page says how to get them." },
  board: { ask: "your board", label: "Your board", how: "Printed on the board under the back cover, as ZyperOS Installer's Board step lists it. A picture of it helps too." },
  version: { ask: "your ZyperOS version", label: "Your ZyperOS version", how: "MENU > About ZyperOS shows it." },
  install: { ask: "how you installed it", label: "How you installed it", how: "ZyperOS Installer's Erase and install, its Update card, its Update over Flash Drive, or System Update on the handheld." },
  restart: { ask: "the Last Restart code", label: "The Last Restart code", how: "MENU > About ZyperOS > Last Restart, for example K1W · 0.6 s." },
  game: { ask: "the game or port", label: "The game or port", how: "Its system, and its file name with the file type, for example .gba or .zip." },
  card: { ask: "your card", label: "Your card", how: "Its brand and size, and if other cards do the same." },
  retry: { ask: "a try on the newest version", label: "A try on the newest version", how: "Try it again on the newest version and say if it still happens." },
  picture: { ask: "a picture or video", label: "A picture or video", how: "Of the screen when it happens. Add a picture under Pictures, or a link to a video in a comment." },
};
const OPEN = r => r && !["closed", "merged", "hidden", "draft", "released"].includes(r.status);
const keys = s => String(s || "").split(",").filter(k => NEEDS[k]);
const words = ks => ks.map(k => NEEDS[k].ask).join(", ");
export const NOTE_MAX = 300;

export async function ask(req, env, ctx, id) {
  const p = await currentPerson(req, env);
  const r = p && (p.roles.has("mod") || await readsLogs(env, id, p)) && await requestById(env.DB, id);
  if (!OPEN(r)) return notFound();
  const f = await req.formData();
  const ks = [...new Set(f.getAll("need").flatMap(v => String(v).split(",")))].filter(k => NEEDS[k]);
  if (!ks.length) return redirect(`/board/${id}#ask`);
  // Once a day a request, so asking cannot become a flood of messages
  if (r.asked_at && r.asked_at > now() - 86400000) return redirect(`/board/${id}#ask`);
  const note = String(f.get("note") || "").replace(/\s+/g, " ").trim().slice(0, NOTE_MAX) || null;
  await env.DB.prepare("UPDATE requests SET asked = ?, asked_note = ?, asked_by = ?, asked_at = ?, asked_reminded = 0 WHERE id = ?").bind(ks.join(","), note, p.id, now(), id).run();
  await addEvent(env.DB, id, `${p.name} asked for ${words(ks)}`, p.id);
  await notify(env, ctx, id, `${p.name} asks you about #${id}: ${words(ks)}. Open the page to answer.`, { to: ["reporter", ...await voters(env, id)], actor: p.id });
  return done(`/board/${id}#ask`, "asked-reporter");
}

const voters = async (env, id) => (await env.DB.prepare("SELECT person_id AS id FROM votes WHERE request_id = ?").bind(id).all()).results.map(x => x.id);

// The reporter's comment or log file answers what was asked
export async function answered(env, ctx, r, p) {
  if (!r.asked || !p || r.person_id !== p.id) return;
  await env.DB.prepare("UPDATE requests SET asked = NULL, asked_note = NULL WHERE id = ?").bind(r.id).run();
  await addEvent(env.DB, r.id, `${p.name} answered`, p.id);
  if (r.asked_by) await notify(env, ctx, r.id, `${p.name} answered on #${r.id}.`, { to: r.asked_by, actor: p.id });
}

// The developer saw the answer somewhere else (a vote's comment, Discord)
export async function markAnswered(req, env, id) {
  const p = await currentPerson(req, env);
  const r = p && (p.roles.has("mod") || await readsLogs(env, id, p)) && await requestById(env.DB, id);
  if (!r) return notFound();
  if (r.asked) {
    await env.DB.prepare("UPDATE requests SET asked = NULL, asked_note = NULL WHERE id = ?").bind(id).run();
    await addEvent(env.DB, id, `${p.name} marked the question answered`, p.id);
  }
  return redirect(`/board/${id}#ask`);
}

// Daily: one reminder 7 days after the ask
export async function remind(env, ctx, t = now()) {
  const due = (await env.DB.prepare(`SELECT id, asked FROM requests WHERE asked IS NOT NULL AND asked_reminded = 0 AND asked_at < ?
    AND status NOT IN ('closed', 'merged', 'hidden', 'draft', 'released')`).bind(t - 7 * 86400000).all()).results;
  for (const r of due) {
    await env.DB.prepare("UPDATE requests SET asked_reminded = 1 WHERE id = ?").bind(r.id).run();
    await notify(env, ctx, r.id, `Still waiting for your answer on #${r.id}: ${words(keys(r.asked))}.`, { to: "reporter" });
  }
}

export async function askBlock(env, r, p) {
  const can = p && OPEN(r) && await readsLogs(env, r.id, p);
  const ks = keys(r.asked);
  if (!ks.length) return "";
  const asker = ks.length && r.asked_by ? await env.DB.prepare("SELECT name FROM people WHERE id = ?").bind(r.asked_by).first() : null;
  const mine = p && r.person_id === p.id;
  const fresh = r.asked_at && r.asked_at > now() - 86400000;
  return html`<section class="ask${ks.length ? " waiting" : ""}" id="ask" aria-label="Questions">
${ks.length ? html`<p class="askhead"><b>Waiting for an answer</b>${asker ? html`<span>${asker.name} asks${mine ? " you" : " the reporter"}</span>` : ""}</p>
<ul class="needs">${ks.map(k => html`<li><b>${NEEDS[k].label}</b><span>${NEEDS[k].how}</span></li>`)}</ul>
${r.asked_note ? html`<p class="asknote">${r.asked_note}</p>` : ""}
${mine ? html`<p class="small">Answer in a comment below${ks.includes("logs") ? ", and add your logs under Logs" : ""}. Your answer ends the wait.</p>` : ""}
${can ? html`<form method="post" action="${`/board/${r.id}/answered`}"><button class="btn quiet">Mark as answered</button></form>` : ""}` : ""}

</section>`;
}

// The form that asks the reporter for what is missing: in Manage, for
// whoever may ask (maintainers and the developers who may open its logs)
export async function askForm(env, r, p) {
  const can = p && OPEN(r) && await readsLogs(env, r.id, p);
  const fresh = r.asked_at && r.asked_at > now() - 86400000;
  if (!can || fresh) return "";
  return html`<details class="askform how"><summary>Ask the reporter</summary>
<form method="post" action="${`/board/${r.id}/ask`}"><fieldset><legend class="small">What is missing?</legend><div class="needpick">${Object.entries(NEEDS).map(([k, n]) => html`<label><input type="checkbox" name="need" value="${k}"> ${n.label}</label>`)}</div></fieldset>
<label for="asknote" class="small">Anything else (optional)</label><textarea id="asknote" name="note" maxlength="${NOTE_MAX}" rows="2"></textarea>
<button class="btn pri">Ask</button><p class="small">The reporter and those who voted hear it. One ask a day.</p></form></details>`;
}

