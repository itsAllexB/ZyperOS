// The maintainer's tools: the New list (accept, merge, close, hide, block)
// and, on a request, needs design, the area and the "Done means" list.
import { revokeAllGrants } from "./oauth/consent.js";
import { editRow } from "./history.js";
import { context } from "./ctx.js";
import { findSimilar } from "./meaning.js";
import { planField } from "./plans.js";
import { award, giveToy, revokeAll } from "./bones.js";
import { problemAccepted, waitingReports } from "./runs.js";
import { html, redirect, done } from "./http.js";
import { now, requestById, setStatus, addEvent, identitiesOf, VOTES, createRequest } from "./db.js";
import { linkPr } from "./github.js";
import { inboxSeen } from "./discord.js";
import { currentPerson } from "./auth/session.js";
import { similar, versions, votesLabel, handhelds, cutTitle, BODY_MAX, BOARD_GROUPS, pickBoard } from "./requests.js";
import { notify } from "./notify.js";
import { dropClaim, leaveAllClaims } from "./claims.js";
import { zyper } from "./pages/zyper.js";
import { page, notFound } from "./pages/layout.js";
import { STATUS, KIND } from "./pages/parts.js";
import { mergeInterest } from "./imports.js";

const NAMES = { discord: "Discord", github: "GitHub", email: "Email link" };
async function maint(req, env) { const p = await currentPerson(req, env); return p && p.roles.has("maint") ? p : null; }
// Moderators (and maintainers): review, close, merge, hide; never accept or block
async function moderator(req, env) { const p = await currentPerson(req, env); return p && p.roles.has("mod") ? p : null; }
const plural = (n, w) => `${n} ${w}${n === 1 ? "" : "s"}`;
const ago = t => { const d = (now() - t) / 60000; return d < 60 ? plural(Math.max(1, Math.round(d)), "minute") : d < 2880 ? plural(Math.round(d / 60), "hour") : d < 86400 ? plural(Math.round(d / 1440), "day") : plural(Math.round(d / 525600), "year"); };

const OTHER_MAX = 200;
export async function closeReasons(env) {
  const stable = (await versions(env)).filter(v => !v.includes("-"))[0] || "the last release";
  return ["Not a ZyperOS thing (a game or a core's own bug)", "Not enough to go on: please post again with steps", "Not planned: it does not fit ZyperOS", `Already done in ${stable}`];
}

export async function inboxPage(req, env, url) {
  const p = await moderator(req, env);
  if (!p) return notFound();
  await inboxSeen(env, p.roles.has("maint"));
  const rows = (await env.DB.prepare("SELECT id FROM requests WHERE status = 'new' ORDER BY created_at, id").all()).results;
  // Reporters who ask to close a request others share
  const asks = (await env.DB.prepare("SELECT id, title FROM requests WHERE close_ask IS NOT NULL AND status IN ('new', 'accepted', 'progress') ORDER BY close_ask_at").all()).results;
  const reps = await waitingReports(env.DB);
  const prList = p.roles.has("maint") ? await unlinkedList(env) : "";
  const repList = reps.length ? html`<section class="mesec"><h2>Test reports without logs <span class="cnt">${reps.length}</span></h2><ul class="minis">${reps.map(x => html`<li><a class="mini" href="${`/board/t/${x.version}/report/${x.id}`}"><span class="ti">${x.name}: ${x.board || x.handheld}</span><span class="minimeta">${x.version} · check it, then count its bones</span></a></li>`)}</ul></section>` : "";
  const askList = html`${prList}${repList}${asks.length ? html`<section class="mesec"><h2>Asks to close <span class="cnt">${asks.length}</span></h2><ul class="minis">${asks.map(x => html`<li><a class="mini" href="${`/board/${x.id}`}"><span class="ti">${x.title}</span><span class="minimeta">#${x.id} · the reporter asks to close it</span></a></li>`)}</ul></section>` : ""}`;
  const drafts = (await env.DB.prepare("SELECT COUNT(*) AS n FROM requests WHERE status = 'draft'").first()).n;
  const draftLink = drafts ? html`<p><a class="btn" href="/board/inbox?drafts=1">Drafts to publish · ${drafts}</a></p>` : "";
  // A maintainer's coding tools' public changes, waiting for them (src/mcp/drafts.js)
  const sess = p.roles.has("maint") ? (await env.DB.prepare("SELECT COUNT(*) AS n FROM mcp_drafts WHERE person_id = ? AND status = 'waiting'").bind(p.id).first()).n : -1;
  const sessLink = sess > 0 ? html`<p><a class="btn pri" href="/board/inbox/sessions">From your sessions · ${sess}</a></p>`
    : sess === 0 ? html`<p><a class="small" href="/board/inbox/sessions">From your sessions</a></p>` : "";
  if (!rows.length) return page({ title: "To review", person: p, crumb: "To review", body: html`<h1>To review</h1>${sessLink}${draftLink}${askList}${asks.length || reps.length || sess > 0 || prList ? "" : html`<div class="lone">${zyper("hop")}<p class="sub">Nothing to review. Every request is sorted.</p></div>`}` });
  // Every waiting post at once, oldest first, each with its own buttons
  const cards = await Promise.all(rows.slice(0, REVIEW_MAX).map(x => reviewCard(env, p, x.id)));
  return page({ title: "To review", person: p, crumb: "To review", body: html`<h1>To review</h1>
<p class="sub">${rows.length} waiting. Accept puts a request on the board; the reporter hears each step.</p>${sessLink}${draftLink}${askList}
<div class="stack">${cards}</div>${rows.length > REVIEW_MAX ? html`<p class="count">The oldest ${REVIEW_MAX} of ${rows.length}. The rest show as these are sorted.</p>` : ""}` });
}

const REVIEW_MAX = 30;
async function reviewCard(env, p, id) {
  const r = await requestById(env.DB, id);
  const who = r.person_id ? await env.DB.prepare("SELECT * FROM people WHERE id = ?").bind(r.person_id).first() : null;
  const via = who ? (await identitiesOf(env.DB, who.id)).map(x => NAMES[x.provider]).join(", ") : r.origin_provider ? NAMES[r.origin_provider] : "";
  const day = who ? (await env.DB.prepare("SELECT COUNT(*) AS n FROM requests WHERE person_id = ? AND created_at > ?").bind(who.id, now() - 86400000).first()).n : 0;
  const burst = who ? (await env.DB.prepare("SELECT COUNT(*) AS n FROM requests WHERE person_id = ? AND created_at > ?").bind(who.id, r.created_at - 600000).first()).n : 0;
  // A post that asked to join an item: that one; else the most similar
  const wants = r.merged_into ? await env.DB.prepare("SELECT id, title, (SELECT COUNT(*) FROM votes WHERE request_id = requests.id) AS votes FROM requests WHERE id = ?").bind(r.merged_into).first() : null;
  const like = wants || (await findSimilar(env, r.title + " " + r.body, r.handheld, { exclude: r.id, includeNew: false }))[0];
  const a = path => `/board/inbox/${r.id}/${path}`;
  return html`<article class="ibx"><p class="meta">${KIND[r.kind]} · ${r.handheld || "Every handheld"}${r.board ? html` · ${r.board}` : ""}${r.found_on ? html` · ${r.found_on}` : ""} · <a href="${`/board/${r.id}`}">#${r.id}</a>${p.roles.has("maint") ? html` · <a href="${`/board/${r.id}/edit?from=inbox`}">Edit</a>` : ""}</p>
<h2>${r.title}</h2>${r.body ? html`<p class="body">${r.body}</p>` : ""}
<p class="from"><span><b>${who ? who.name : r.origin_name || "someone"}</b>${via ? html` via ${via}` : ""}</span>
${who ? html`<span>${who.discord_created_at ? `Discord account ${ago(who.discord_created_at)} old` : `on the board for ${ago(who.created_at)}`}</span><span class="${burst >= 3 ? "flag" : ""}">${burst >= 3 ? `${burst} posts in 10 minutes` : `${day} ${day === 1 ? "post" : "posts"} today`}</span>` : ""}</p>
${wants ? html`<p class="looks">Wants to join #${wants.id}: <b>${wants.title}</b>.</p>` : like ? html`<p class="looks">Looks like <b>#${like.id} ${like.title}</b> (${votesLabel(like.votes)}).</p>` : ""}
<div class="ibtn">${p.roles.has("maint") ? html`<form method="post" action="${a("accept")}"><button class="btn pri full">Accept</button></form>` : ""}
<a class="btn" href="${like ? a("merge/" + like.id) : a("merge")}">${like ? `Merge into #${like.id}` : "Merge into…"}</a>
<a class="btn" href="${a("close")}">Close…</a><form method="post" action="${a("hide")}"><button class="btn full">Hide</button></form></div>
${burst >= 3 && who && p.roles.has("maint") ? html`<form method="post" action="${a("block")}"><button class="btn quiet warn full">Hide all from ${who.name} and block</button></form>` : ""}
</article>`;
}

// Pull requests from outside with no Board item (src/github.js keeps them):
// Link to an item, Make an item from it in the author's name, or Not needed
async function unlinkedList(env) {
  const rows = (await env.DB.prepare("SELECT * FROM unlinked_prs WHERE dismissed = 0 ORDER BY created_at, number").all()).results;
  if (!rows.length) return "";
  const a = (n, path) => `/board/inbox/pr/${n}/${path}`;
  return html`<section class="mesec"><h2>Pull requests without a Board item <span class="cnt">${rows.length}</span></h2>
<p class="sub">Link each to the item it works on, or make one from it in the author's name, so everyone sees what is being worked on.</p>
${rows.map(u => html`<article class="ibx"><p class="meta"><a href="${u.url}">#${u.number}</a> · by ${u.author_login} · ${u.state === "merged" ? "merged" : "open"}</p>
<h2>${u.title}</h2>
<form class="row2 prrow" method="post" action="${a(u.number, "link")}"><input name="item" inputmode="numeric" pattern="[0-9]+" placeholder="Item #" aria-label="Item number" required>
<select name="rel" aria-label="How"><option value="fixes">Fixes</option><option value="part">Part of</option></select><button class="btn pri">Link</button></form>
<form class="row2 prrow prmake" method="post" action="${a(u.number, "make")}"><select name="kind" aria-label="Kind"><option value="idea">Idea</option><option value="bug">Bug</option></select><button class="btn">Make an item</button></form>
<form method="post" action="${a(u.number, "dismiss")}"><button class="btn quiet full">Not needed</button></form></article>`)}</section>`;
}
async function unlinked(req, env, n) {
  const p = await maint(req, env);
  const u = p && await env.DB.prepare("SELECT * FROM unlinked_prs WHERE number = ? AND dismissed = 0").bind(n).first();
  return p && u ? [p, u] : [null, null];
}
export async function prLink(req, env, ctx, n) {
  const [p, u] = await unlinked(req, env, n);
  if (!p) return notFound();
  const f = await req.formData();
  const id = Number(String(f.get("item") || "").replace(/^#/, ""));
  const r = Number.isInteger(id) && id > 0 && await env.DB.prepare("SELECT id FROM requests WHERE id = ? AND status NOT IN ('hidden', 'draft', 'new')").bind(id).first();
  if (!r) return done("/board/inbox", "noitem");
  await linkPr(env, ctx, u, id, f.get("rel") === "part" ? "part" : "fixes");
  return done("/board/inbox", "linked");
}
// The item is the author's: theirs now when they signed in with that GitHub
// account, else at their first sign-in (as the imports are)
export async function prMake(req, env, ctx, n) {
  const [p, u] = await unlinked(req, env, n);
  if (!p) return notFound();
  const f = await req.formData();
  const kind = f.get("kind") === "bug" ? "bug" : "idea";
  const who = await env.DB.prepare("SELECT person_id FROM identities WHERE provider = 'github' AND provider_id = ?").bind(u.author_id).first();
  const id = await createRequest(env.DB, { kind, title: cutTitle(u.title) || `Pull request #${u.number}`, body: `From pull request #${u.number}.`,
    handheld: "Every handheld", status: "accepted", person_id: who ? who.person_id : null,
    origin_provider: "github", origin_id: u.author_id, origin_name: u.author_login, origin_url: u.url });
  await addEvent(env.DB, id, `Made from pull request #${u.number}`, p.id);
  await linkPr(env, ctx, u, id, "fixes");
  return redirect(`/board/${id}`);
}
export async function prDismiss(req, env, n) {
  const [p] = await unlinked(req, env, n);
  if (!p) return notFound();
  await env.DB.prepare("UPDATE unlinked_prs SET dismissed = 1 WHERE number = ?").bind(n).run();
  return done("/board/inbox", "dismissed");
}

// Where to go after an action: back to the request when it came from there
async function backTo(req, fallback) {
  try { const f = await req.clone().formData(); return f.get("back") === "1" ? fallback : "/board/inbox"; } catch { return "/board/inbox"; }
}

// A maintainer edits the title, text, kind and handheld
export async function editPage(req, env, id) {
  const p = await maint(req, env);
  const r = p && await requestById(env.DB, id);
  if (!r) return notFound();
  // From the review card: back to the review, the post still waiting there
  const inbox = new URL(req.url).searchParams.get("from") === "inbox";
  const back = inbox ? "/board/inbox" : `/board/${id}`;
  return page({ title: "Edit", person: p, body: html`<a class="back" href="${back}">${inbox ? "‹ To review" : "‹ The request"}</a><h1>Edit #${id}</h1>
<form method="post" action="${`/board/${id}/edit`}" class="form">${inbox ? html`<input type="hidden" name="from" value="inbox">` : ""}
<div class="field"><label for="title"><span>Title</span></label><input id="title" name="title" value="${r.title}" maxlength="120" required></div>
<div class="field"><label for="body"><span>Text</span></label><textarea id="body" name="body">${r.body}</textarea></div>
<div class="trio"><div class="field"><label for="kind"><span>Kind</span></label><select id="kind" name="kind">${[["bug", "Bug"], ["idea", "Idea"]].map(([v, t]) => html`<option value="${v}"${r.kind === v ? " selected" : ""}>${t}</option>`)}</select></div>
<div class="field"><label for="handheld"><span>Handheld</span></label><select id="handheld" name="handheld">${handhelds().includes(r.handheld) ? "" : html`<option selected>${r.handheld}</option>`}${handhelds().map(h => html`<option${h === r.handheld ? " selected" : ""}>${h}</option>`)}</select></div>
<div class="field"><label for="board"><span>Board</span></label><select id="board" name="board"><option value="">None or not sure</option>${BOARD_GROUPS.map(g => html`<optgroup label="${g.label}">${g.names.map(n => html`<option${n === r.board ? " selected" : ""}>${n}</option>`)}</optgroup>`)}</select></div>
</div><!-- /trio -->
<div class="formfoot"><a class="back" href="${back}">Cancel</a><button class="btn pri" type="submit">Save</button></div></form>` });
}

export async function saveEdit(req, env, id) {
  const p = await maint(req, env);
  const r = p && await requestById(env.DB, id);
  if (!r) return notFound();
  const f = await req.formData();
  const title = cutTitle(f.get("title")) || r.title;
  const body = f.get("body") == null ? r.body : String(f.get("body")).trim().slice(0, BODY_MAX);
  const kind = f.get("kind") === "bug" || f.get("kind") === "idea" ? f.get("kind") : r.kind;
  const hh = handhelds().includes(f.get("handheld")) || f.get("handheld") === r.handheld ? f.get("handheld") : r.handheld;
  const board = pickBoard(f, hh);
  // A changed text is read again (src/translate.js), and the original of the
  // old text goes with it, so what a moderator removed stays removed
  const changed = title !== r.title || (body || "") !== (r.body || "");
  const who = { requestId: id, personId: p.id, via: context().via || null };
  await env.DB.batch([
    env.DB.prepare(`UPDATE requests SET title = ?, body = ?, kind = ?, handheld = ?, board = ?, updated_at = ?${changed ? ", lang = NULL, orig_title = NULL, orig_body = NULL" : ""} WHERE id = ?`).bind(title, body, kind, hh, board, now(), id),
    ...(title !== r.title ? [editRow(env.DB, { ...who, field: "title", old: r.title, neu: title })] : []),
    ...((body || "") !== (r.body || "") ? [editRow(env.DB, { ...who, field: "body", old: r.body || "", neu: body || "" })] : []),
  ]);
  return done(f.get("from") === "inbox" ? "/board/inbox" : `/board/${id}`, "edited");
}

// Moderation: a maintainer hides a comment
export async function hideComment(req, env, cid) {
  const p = await moderator(req, env);
  const c = p && await env.DB.prepare("SELECT request_id FROM comments WHERE id = ?").bind(cid).first();
  if (!c) return notFound();
  await env.DB.prepare("UPDATE comments SET hidden = 1 WHERE id = ?").bind(cid).run();
  return done(`/board/${c.request_id}`, "hidden-comment");
}

async function inboxItem(req, env, id, who = maint) {
  const p = await who(req, env);
  // A moderator works on what the board shows; hidden items and drafts are maintainers'
  if (p && !p.roles.has("maint")) {
    const st = await env.DB.prepare("SELECT status FROM requests WHERE id = ?").bind(id).first();
    if (!st || ["hidden", "draft"].includes(st.status)) return [null, null];
  }
  const r = p && await requestById(env.DB, id);
  return p && r ? [p, r] : [null, null];
}

export async function accept(req, env, ctx, id) {
  const [p, r] = await inboxItem(req, env, id);
  if (!p) return notFound();
  await setStatus(env.DB, id, "accepted", "Accepted");
  await notify(env, ctx, id, "Accepted. Your request is on the board now.", { to: "reporter", actor: p.id, origin: true });
  // The reporter's first confirmed deed of this request
  if (r.person_id && r.person_id !== p.id) {
    await award(env, r.person_id, r.kind === "bug" ? "bug_ok" : "idea_ok", `req:${id}`, 10, { ctx });
    if (r.kind === "bug") await giveToy(env, ctx, r.person_id, "ball", `req:${id}`);
    if (r.kind === "bug") await problemAccepted(env, ctx, id);
  }
  return done("/board/inbox", "accepted");
}

export async function hide(req, env, ctx, id) {
  const [p] = await inboxItem(req, env, id, moderator);
  if (!p) return notFound();
  await dropClaim(env.DB, id);
  await setStatus(env.DB, id, "hidden", "Hidden");
  return done(await backTo(req, `/board/${id}`), "hidden");
}

export async function closePage(req, env, id, url) {
  const [p, r] = await inboxItem(req, env, id, moderator);
  if (!p) return notFound();
  const back = url && url.searchParams.get("back") === "1";
  return page({ title: "Close", person: p, body: html`<a class="back" href="${back ? `/board/${id}` : "/board/inbox"}">‹ ${back ? "The request" : "To review"}</a><h1>Close with a reason</h1>
<p class="sub">"${r.title}". The reporter sees the reason.</p>
<div class="stack">${(await closeReasons(env)).map(t => html`<form method="post" action="${`/board/inbox/${id}/close`}"><input type="hidden" name="reason" value="${t}">${back ? html`<input type="hidden" name="back" value="1">` : ""}<button class="btn full left">${t}</button></form>`)}
<form method="post" action="${`/board/inbox/${id}/close`}" class="stack">${back ? html`<input type="hidden" name="back" value="1">` : ""}
<div class="field"><label for="other"><span>Another reason</span></label><textarea id="other" name="other" rows="2" maxlength="${OTHER_MAX}" required placeholder="In a few words, for the reporter"></textarea></div>
<button class="btn full">Close with this reason</button></form></div>` });
}

export async function close(req, env, ctx, id) {
  const [p] = await inboxItem(req, env, id, moderator);
  if (!p) return notFound();
  const f = await req.formData();
  // One of the reasons, or the maintainer's own words in one line
  const other = String(f.get("other") || "").replace(/\s+/g, " ").trim().slice(0, OTHER_MAX);
  const reason = other || String(f.get("reason") || "");
  if (!other && !(await closeReasons(env)).includes(reason)) return page({ title: "Close", status: 400, body: html`<h1>Pick one of the reasons</h1><p><a href="${`/board/inbox/${id}/close`}">Back</a></p>` });
  await dropClaim(env.DB, id);
  await setStatus(env.DB, id, "closed", "Closed: " + reason, { close_reason: reason });
  await notify(env, ctx, id, "Closed: " + reason, { to: "reporter", actor: p.id, origin: true });
  return done(f.get("back") === "1" ? `/board/${id}` : "/board/inbox", "closed");
}

const BOARD = "('accepted', 'progress', 'ready', 'released')";
export async function mergeSearch(req, env, id, url) {
  const [p, r] = await inboxItem(req, env, id, moderator);
  if (!p) return notFound();
  const q = (url.searchParams.get("q") || "").trim();
  const back = url.searchParams.get("back") === "1" ? "?back=1" : "";
  const num = q.match(/^#?(\d+)$/);
  let rows = [];
  if (num) {
    const hit = await env.DB.prepare(`SELECT r.id, r.title, r.status, r.handheld, ${VOTES} AS votes FROM requests r WHERE r.id = ? AND r.id != ? AND r.status IN ${BOARD}`).bind(Number(num[1]), id).first();
    if (hit) rows.push(hit);
  }
  for (const s of await findSimilar(env, q && !num ? q : r.title + " " + r.body, r.handheld, { exclude: id, includeNew: false })) if (!rows.some(x => x.id === s.id)) rows.push(s);
  return page({ title: "Merge into", body: html`<a class="back" href="/board/inbox">‹ To review</a><h1>Merge "${r.title}" into…</h1>
<p class="sub">Its votes and followers move. The reporter hears where it went.</p>
<form method="get" class="stack" role="search">${back ? html`<input type="hidden" name="back" value="1">` : ""}<label for="q">Find by words or by number (#41)</label><input id="q" name="q" value="${q}" autocomplete="off" autofocus></form>
<ul class="simlist">${rows.length ? rows.map(s => html`<li><span><b>#${s.id} ${s.title}</b><small>${STATUS[s.status]} · ${votesLabel(s.votes)} · ${s.handheld || "Every handheld"}</small></span><a class="btn" href="${`/board/inbox/${id}/merge/${s.id}${back}`}">Pick</a></li>`) : html`<li class="small">Nothing found. Try other words or a number.</li>`}</ul>` });
}

export async function mergeConfirm(req, env, id, target, url) {
  const [p, r] = await inboxItem(req, env, id, moderator);
  const t = p && await requestById(env.DB, target);
  if (!p || !t || target === id) return notFound();
  const card = (x, label) => html`<div class="box"><p class="meta">${label} · #${x.id} · ${STATUS[x.status]} · ${votesLabel(x.votes)}</p><h2>${x.title}</h2>${x.body ? html`<p class="body">${x.body}</p>` : ""}</div>`;
  return page({ title: "Merge", body: html`<a class="back" href="${`/board/inbox/${id}/merge`}">‹ Find another</a><h1>Merge these two?</h1>
<div class="pair">${card(r, "This one")}${card(t, "Into")}</div>
<form method="post" action="${`/board/inbox/${id}/merge/${target}`}">${url && url.searchParams.get("back") === "1" ? html`<input type="hidden" name="back" value="1">` : ""}<button class="btn pri full">Merge</button></form>` });
}

export async function merge(req, env, ctx, id, target) {
  const [p] = await inboxItem(req, env, id, moderator);
  const t = p && await env.DB.prepare(`SELECT id, title FROM requests WHERE id = ? AND status IN ${BOARD}`).bind(target).first();
  if (!p || !t || target === id) return notFound();
  const db = env.DB;
  await db.batch([
    db.prepare(`INSERT INTO votes (request_id, person_id, imported) SELECT ?, person_id, imported FROM votes WHERE request_id = ?
      ON CONFLICT DO UPDATE SET imported = MAX(imported, excluded.imported)`).bind(target, id),
    db.prepare("INSERT OR IGNORE INTO follows (request_id, person_id) SELECT ?, person_id FROM follows WHERE request_id = ?").bind(target, id),
    db.prepare("INSERT OR IGNORE INTO follows (request_id, person_id) SELECT ?, person_id FROM requests WHERE id = ? AND person_id IS NOT NULL").bind(target, id),
    db.prepare("DELETE FROM votes WHERE request_id = ?").bind(id),
  ]);
  await mergeInterest(db, id, target);
  await dropClaim(db, id);
  await setStatus(db, id, "merged", `Merged into #${target}`, { merged_into: target });
  await addEvent(db, target, `#${id} merged into this`);
  // The first reporter keeps the credit; the second gets a little for helping
  const second = await db.prepare("SELECT person_id FROM requests WHERE id = ?").bind(id).first();
  if (second && second.person_id && second.person_id !== p.id) await award(env, second.person_id, "merged_second", `req:${id}`, 5, { ctx });
  await notify(env, ctx, id, `Merged into #${target}: ${t.title}`, { to: "reporter", actor: p.id, origin: true });
  return done(await backTo(req, `/board/${target}`), "merged");
}

export async function block(req, env, ctx, id) {
  const [p, r] = await inboxItem(req, env, id);
  if (!p || !r.person_id) return notFound();
  await env.DB.batch([
    env.DB.prepare("UPDATE people SET blocked = 1 WHERE id = ?").bind(r.person_id),
    env.DB.prepare("UPDATE requests SET status = 'hidden', updated_at = ? WHERE person_id = ?").bind(now(), r.person_id),
    env.DB.prepare("DELETE FROM sessions WHERE person_id = ?").bind(r.person_id),
  ]);
  await leaveAllClaims(env, r.person_id);
  await revokeAll(env, ctx, r.person_id, "Blocked");
  await revokeAllGrants(env, r.person_id);
  return done("/board/inbox", "blocked");
}

// On a request's page
export async function toggleDesign(req, env, id) {
  const p = await maint(req, env);
  if (!p) return notFound();
  const r = await env.DB.prepare("UPDATE requests SET needs_design = 1 - needs_design WHERE id = ? RETURNING needs_design").bind(id).first();
  if (r) await addEvent(env.DB, id, r.needs_design ? "Needs design" : "Design is agreed", p.id);
  return done(`/board/${id}`, "saved");
}
// A bug that was a crash: its reporter finds the secret Squeaky Duck
export async function markCrash(req, env, ctx, id) {
  const p = await maint(req, env);
  if (!p) return notFound();
  const r = await env.DB.prepare("UPDATE requests SET crash = 1 WHERE id = ? AND kind = 'bug' AND crash = 0 RETURNING person_id").bind(id).first();
  if (r && r.person_id && r.person_id !== p.id) await giveToy(env, ctx, r.person_id, "duck", `req:${id}`);
  return done(`/board/${id}`, "saved");
}
export async function setArea(req, env, id) {
  const p = await maint(req, env);
  if (!p) return notFound();
  const a = String((await req.formData()).get("area"));
  const AREAS = { firmware: "Firmware", site: "Site", discord: "Discord" };
  if (AREAS[a]) {
    const r = await env.DB.prepare("UPDATE requests SET area = ? WHERE id = ? AND COALESCE(area, '') != ? RETURNING id").bind(a, id, a).first();
    if (r) await addEvent(env.DB, id, `Area: ${AREAS[a]}`, p.id);
  }
  return done(`/board/${id}`, "saved");
}
export async function editDone(req, env, id) {
  const p = await maint(req, env);
  if (!p) return notFound();
  const f = await req.formData(), db = env.DB;
  const add = String(f.get("add") || "").trim().slice(0, 200);
  if (add) {
    await db.prepare("INSERT INTO done_items (request_id, text, pos) VALUES (?, ?, (SELECT COALESCE(MAX(pos), 0) + 1 FROM done_items WHERE request_id = ?))").bind(id, add, id).run();
    await addEvent(db, id, `Done means: added "${add}"`, p.id);
  }
  if (f.get("tick")) {
    const d = await db.prepare("UPDATE done_items SET ok = 1 - ok WHERE id = ? AND request_id = ? RETURNING text, ok").bind(Number(f.get("tick")), id).first();
    if (d) await addEvent(db, id, `Done means: ${d.ok ? "ticked" : "unticked"} "${d.text}"`, p.id);
  }
  if (f.get("remove")) {
    const d = await db.prepare("DELETE FROM done_items WHERE id = ? AND request_id = ? RETURNING text").bind(Number(f.get("remove")), id).first();
    if (d) await addEvent(db, id, `Done means: removed "${d.text}"`, p.id);
  }
  return done(`/board/${id}`, "saved");
}

export async function doneBlock(env, r, p) {
  const items = (await env.DB.prepare("SELECT id, text, ok FROM done_items WHERE request_id = ? ORDER BY pos, id").bind(r.id).all()).results;
  const m = p && p.roles.has("maint");
  if (!items.length && !m) return "";
  return html`<div class="wk-done"><h3>Done means</h3><ul class="done">${items.map(d => html`<li class="${d.ok ? "ok" : ""}">${m ? html`<form method="post" action="${`/board/${r.id}/done`}"><input type="hidden" name="tick" value="${d.id}"><button class="tick" aria-label="${d.ok ? "Not done" : "Done"}"></button></form>` : ""}<span>${d.text}</span>${m ? html`<form method="post" action="${`/board/${r.id}/done`}" class="rm"><input type="hidden" name="remove" value="${d.id}"><button class="x" aria-label="${"Remove: " + d.text}">×</button></form>` : ""}</li>`)}</ul>
${m ? html`<form method="post" action="${`/board/${r.id}/done`}" class="row2"><input name="add" placeholder="Add a line" aria-label="Add a line" maxlength="200"><button class="btn">Add</button></form>` : ""}</div>`;
}

// Manage: the team's controls on an item, in one menu. A moderator gets
// Close, Merge and Hide; a maintainer all of them
export function manageItems(r, p, choices = []) {
  if (!p || !p.roles.has("mod")) return "";
  const moderate = html`<a class="mi" href="${`/board/inbox/${r.id}/close?back=1`}">Close…</a><a class="mi" href="${`/board/inbox/${r.id}/merge?back=1`}">Merge into…</a>
<form method="post" action="${`/board/inbox/${r.id}/hide`}"><input type="hidden" name="back" value="1"><button class="mi">Hide</button></form>`;
  if (!p.roles.has("maint")) return moderate;
  return html`<a class="mi" href="${`/board/${r.id}/edit`}">Edit</a>
<form method="post" action="${`/board/${r.id}/needs-design`}"><button class="mi">${r.needs_design ? "Design is agreed" : "Needs design"}</button></form>
${r.kind === "bug" && !r.crash ? html`<form method="post" action="${`/board/${r.id}/crash`}"><button class="mi" title="Its reporter finds a secret toy">It was a crash</button></form>` : ""}
<form method="post" action="${`/board/${r.id}/area`}" class="row2"><label for="area">Area</label><select id="area" name="area">${[["firmware", "Firmware"], ["site", "Site"], ["discord", "Discord"]].map(([v, t]) => html`<option value="${v}"${r.area === v ? " selected" : ""}>${t}</option>`)}</select><button class="btn">Set</button></form>
${planField(r, choices)}
<hr>${moderate}`;
}
