// The board: what people asked for, as one list. A status tab, then words, a
// handheld, a kind and the sort narrow it, so people find theirs before posting.
import { html } from "../http.js";
import { listRequests } from "../db.js";
import { currentPerson } from "../auth/session.js";
import { handhelds } from "../requests.js";
import { page } from "./layout.js";
import { row } from "./parts.js";
import { px } from "./pixel.js";
import { zyper } from "./zyper.js";
import { plannedVersions } from "../plans.js";
import { latestRun } from "../runs.js";
import { packCard } from "../pack.js";

const TABS = [["open", "Open"], ["ready", "Ready to test"], ["released", "Released"]];

export async function boardPage(req, env, url) {
  const p = await currentPerson(req, env);
  const sp = url.searchParams;
  // The old links: ?f=top and ?f=newest were sorts
  let tab = sp.get("f") || "open", sort = sp.get("sort") || "top";
  if (tab === "newest") { tab = "open"; sort = "newest"; }
  if (tab === "top") tab = "open";
  const dev = p && !p.blocked && (p.roles.has("dev") || p.roles.has("maint"));
  if (!TABS.some(x => x[0] === tab) && !(tab === "new" && p) && !(tab === "picked" && dev)) tab = "open";
  if (sort !== "newest") sort = "top";
  const q = String(sp.get("q") || "").trim().slice(0, 80);
  const hhs = handhelds().filter(h => h !== "Every handheld" && h !== "Another handheld");
  const hh = hhs.includes(sp.get("hh")) ? sp.get("hh") : "";
  const kind = ["bug", "idea"].includes(sp.get("kind")) ? sp.get("kind") : "";
  // Reads that do not wait for each other run at once
  const [plans, run, pc] = await Promise.all([plannedVersions(env.DB), latestRun(env.DB), packCard(env, p)]);
  const v = plans.includes(sp.get("v")) ? sp.get("v") : "";
  const rows = await listRequests(env.DB, { tab, sort, q, hh, kind, planned: v, viewerId: p ? p.id : 0 });
  const tabs = [...TABS, ...(p ? [["new", "New"]] : []), ...(dev ? [["picked", "Picked"]] : [])];
  // A tab keeps the words, handheld, kind and sort
  const keep = k => { const u = new URLSearchParams(); if (k !== "open") u.set("f", k); if (q) u.set("q", q); if (hh) u.set("hh", hh); if (kind) u.set("kind", kind); if (v) u.set("v", v); if (sort !== "top") u.set("sort", sort); const s = u.toString(); return "/board" + (s ? "?" + s : ""); };
  const narrowed = q || hh || kind || v;
  const clear = "/board" + (() => { const u = new URLSearchParams(); if (tab !== "open") u.set("f", tab); if (sort !== "top") u.set("sort", sort); const x = u.toString(); return x ? "?" + x : ""; })();
  const opt = (v, t, cur) => html`<option value="${v}"${v === cur ? " selected" : ""}>${t}</option>`;
  return page({ title: "Bugs and ideas", person: p || null, body: html`<div class="boardhead"><div><h1>Bugs and ideas</h1>
<p class="sub">Tell us what broke or what you want. Vote for what should come next, and follow it to the release.</p>
${run ? html`<p class="boardlinks"><a href="${`/board/t/${run.version}`}">Testing ${run.version}? Your tests</a></p>` : ""}</div>
<a class="btn pri" href="/board/new">Post a bug or idea</a></div>
${pc}
<form class="${plans.length ? "finder plans" : "finder"}" method="get" action="/board" role="search">${tab !== "open" ? html`<input type="hidden" name="f" value="${tab}">` : ""}
<label class="searchin"><span class="sr">Search</span>${px("find")}<input type="search" name="q" value="${q}" placeholder="Search bugs and ideas" autocomplete="off"></label>
<label><span class="sr">Handheld</span><select name="hh">${opt("", "Every handheld", hh)}${hhs.map(h => opt(h, h, hh))}</select></label>
<label><span class="sr">Kind</span><select name="kind">${opt("", "Bugs and ideas", kind)}${opt("bug", "Bugs", kind)}${opt("idea", "Ideas", kind)}</select></label>
${plans.length ? html`<label><span class="sr">Planned for</span><select name="v">${opt("", "Any version", v)}${plans.map(x => opt(x, `Planned for ${x}`, v))}</select></label>` : ""}
<label><span class="sr">Sort</span><select name="sort">${opt("top", "Most votes", sort)}${opt("newest", "Newest", sort)}</select></label>
<button class="btn" type="submit">Find</button></form>
<nav class="chips" aria-label="Show">${tabs.map(([k, t]) => html`<a href="${keep(k)}"${k === tab ? html` aria-current="page"` : ""}>${t}</a>`)}</nav>
${tab === "new" ? html`<p class="small">New requests wait for a maintainer. Only signed-in people see them.</p>` : ""}
${tab === "picked" ? html`<p class="small">What you saved. Others see you are interested in these; claim one when you start.</p>` : ""}
${narrowed ? html`<p class="found small">${rows.length === 1 ? "1 request" : `${rows.length} requests`}${q ? html` for "${q}"` : ""}${v ? html` · <a href="${`/board/v/${v}`}">All of ${v}</a>` : ""} · <a href="${clear}">Clear</a></p>` : ""}
<ol class="rows">${rows.length ? rows.map(r => row(r, { dev })) : html`<li class="empty">${zyper("", "small")}<span>${narrowed ? html`Nothing matches. Is it new? <a href="/board/new">Post it</a>.` : tab === "open" ? html`No requests here yet. Be the first: <a href="/board/new">post a bug or an idea</a>.` : "Nothing here right now."}</span></li>`}</ol>` });
}
