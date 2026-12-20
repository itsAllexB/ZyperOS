// The Board's queries, one function each. `db` is env.DB (D1).

import { context } from "./ctx.js";
import { refreshSeasoned, COUNTS_NOW } from "./trust.js";

export const now = () => Date.now();
// The tool that made a change, kept beside the history line (src/mcp/act.js)
const viaTool = () => { const v = context().via; return v ? String(v).slice(0, 40) : null; };

export async function createPerson(db, { name, email = null, discordCreatedAt = null }) {
  const r = await db.prepare("INSERT INTO people (name, email, created_at, discord_created_at) VALUES (?, ?, ?, ?) RETURNING id")
    .bind(name, email, now(), discordCreatedAt).first();
  await refreshSeasoned(db, r.id);
  return r.id;
}
export const personById = (db, id) => db.prepare("SELECT * FROM people WHERE id = ?").bind(id).first();

export const identity = (db, provider, providerId) =>
  db.prepare("SELECT person_id, login FROM identities WHERE provider = ? AND provider_id = ?").bind(provider, String(providerId)).first();
export async function addIdentity(db, provider, providerId, personId, login = null) {
  await db.prepare("INSERT INTO identities (provider, provider_id, person_id, login) VALUES (?, ?, ?, ?)")
    .bind(provider, String(providerId), personId, login).run();
}
export async function identitiesOf(db, personId) {
  return (await db.prepare("SELECT provider, provider_id, login FROM identities WHERE person_id = ?").bind(personId).all()).results;
}

const REQUEST_FIELDS = ["kind", "title", "body", "status", "area", "handheld", "board", "found_on", "installed", "restart", "person_id",
  "origin_provider", "origin_id", "origin_name", "origin_url", "needs_design"];
export async function createRequest(db, fields) {
  const cols = REQUEST_FIELDS.filter(k => fields[k] !== undefined);
  const t = now();
  const r = await db.prepare(`INSERT INTO requests (${cols.join(", ")}, created_at, updated_at) VALUES (${cols.map(() => "?").join(", ")}, ?, ?) RETURNING id`)
    .bind(...cols.map(k => fields[k]), t, t).first();
  return r.id;
}

// Votes that count: people not blocked and seasoned (src/trust.js); a vote
// from the old Discord and GitHub threads counts at once, while it waits for
// its person (pending_interest) and after they sign in (imported)
export const VOTES = `((SELECT COUNT(*) FROM votes v JOIN people p ON p.id = v.person_id WHERE v.request_id = r.id
    AND (${COUNTS_NOW} OR (v.imported = 1 AND p.blocked = 0 AND p.deleted_at IS NULL)))
  + (SELECT COUNT(*) FROM pending_interest w WHERE w.request_id = r.id AND w.vote = 1))`;
const COUNTS = `${VOTES} AS votes`;
const MERGED = `(EXISTS (SELECT 1 FROM prs WHERE request_id = r.id AND rel = 'fixes') AND NOT EXISTS (SELECT 1 FROM prs WHERE request_id = r.id AND rel = 'fixes' AND state != 'merged')) AS merged`;
export const requestById = (db, id, viewerId = 0) =>
  db.prepare(`SELECT r.*, ${COUNTS}, ${MERGED},
      EXISTS (SELECT 1 FROM votes WHERE request_id = r.id AND person_id = ?) AS voted,
      EXISTS (SELECT 1 FROM follows WHERE request_id = r.id AND person_id = ?) AS followed
    FROM requests r WHERE r.id = ?`).bind(viewerId, viewerId, id).first();

// The board's lists: a status tab, then words, a handheld and a kind to narrow it
const TABS = {
  open: "r.status IN ('accepted', 'progress', 'ready')",
  ready: "r.status = 'ready'",
  released: "r.status = 'released'",
  new: "r.status = 'new'",
};
// Top: what is in progress first, whatever its votes, then the most voted
const SORTS = { top: "(r.status = 'progress') DESC, votes DESC, r.id DESC", newest: "r.id DESC" };
// author: the person's Board name, or for an item moved here, the name it had
// on Discord or GitHub (the tracker is never shown as a source)
export async function listRequests(db, { tab = "open", sort = "top", q = "", hh = "", kind = "", planned = "", viewerId = 0, limit = 200 } = {}) {
  const where = [TABS[tab] || TABS.open], binds = [];
  // A developer's picks: the open items they marked Interested
  if (tab === "picked") { where[0] = TABS.open; where.push("EXISTS (SELECT 1 FROM interest i WHERE i.request_id = r.id AND i.person_id = ?)"); binds.push(viewerId); }
  // Every word in the title or the text, as typed (at most 6 words)
  for (const w of String(q).toLowerCase().split(/\s+/).filter(Boolean).slice(0, 6)) {
    where.push("(lower(r.title) LIKE ? ESCAPE '\\' OR lower(r.body) LIKE ? ESCAPE '\\')");
    const like = "%" + w.replace(/[\\%_]/g, x => "\\" + x) + "%"; binds.push(like, like);
  }
  if (hh) { where.push("(r.handheld = ? OR r.handheld = 'Every handheld' OR r.handheld IS NULL)"); binds.push(hh); }
  if (kind === "bug" || kind === "idea") { where.push("r.kind = ?"); binds.push(kind); }
  if (planned) { where.push("r.planned_for = ?"); binds.push(planned); }
  const order = tab === "released" && sort === "top" ? "r.updated_at DESC, r.id DESC" : SORTS[sort] || SORTS.top;
  return (await db.prepare(`SELECT r.id, r.kind, r.title, r.status, r.handheld, r.asked, r.ready_in, r.released_in, r.needs_design, r.planned_for, ${COUNTS}, ${MERGED},
      COALESCE((SELECT name FROM people WHERE id = r.person_id), CASE WHEN r.origin_provider IN ('discord', 'github') THEN NULLIF(r.origin_name, '') END) AS author,
      EXISTS (SELECT 1 FROM votes WHERE request_id = r.id AND person_id = ?) AS voted,
      EXISTS (SELECT 1 FROM interest WHERE request_id = r.id AND person_id = ?) AS mine_look,
      (SELECT COUNT(*) FROM comments c WHERE c.request_id = r.id AND c.hidden = 0) AS comments,
      (SELECT COUNT(*) FROM interest i JOIN people pe ON pe.id = i.person_id WHERE i.request_id = r.id AND pe.blocked = 0 AND pe.deleted_at IS NULL) AS looking
    FROM requests r WHERE ${where.join(" AND ")} ORDER BY ${order} LIMIT ?`).bind(viewerId, viewerId, ...binds, limit).all()).results;
}

const STATUS_EXTRA = ["ready_in", "released_in", "merged_into", "close_reason", "needs_design", "area", "taken_down_from"];
export async function setStatus(db, id, status, eventText, extra = {}, personId = null) {
  // Only a reporter's own take-down keeps the step to open it again; any other change ends it
  if (!("taken_down_from" in extra)) extra = { ...extra, taken_down_from: null };
  const keys = Object.keys(extra);
  for (const k of keys) if (!STATUS_EXTRA.includes(k)) throw new Error("not a request field: " + k);
  const t = now();
  await db.batch([
    db.prepare(`UPDATE requests SET status = ?, updated_at = ?${keys.map(k => `, ${k} = ?`).join("")} WHERE id = ?`)
      .bind(status, t, ...keys.map(k => extra[k]), id),
    ...(eventText ? [db.prepare("INSERT INTO events (request_id, text, person_id, created_at, step, via) VALUES (?, ?, ?, ?, ?, ?)").bind(id, eventText, personId, t, status, viaTool())] : []),
  ]);
}
// personId: whose name the text carries, so deleting the account can take it out
export async function addEvent(db, requestId, text, personId = null) {
  await db.prepare("INSERT INTO events (request_id, text, person_id, created_at, step, via) VALUES (?, ?, ?, ?, (SELECT status FROM requests WHERE id = ?), ?)").bind(requestId, text, personId, now(), requestId, viaTool()).run();
}
export async function events(db, requestId) {
  return (await db.prepare("SELECT text, created_at, step, via FROM events WHERE request_id = ? ORDER BY created_at, id").bind(requestId).all()).results;
}

const COUNTABLE = { requests: "requests", comments: "comments" };
export async function countSince(db, table, personId, sinceMs) {
  const t = COUNTABLE[table];
  if (!t) throw new Error("cannot count " + table);
  const r = await db.prepare(`SELECT COUNT(*) AS n FROM ${t} WHERE person_id = ? AND created_at >= ?`).bind(personId, sinceMs).first();
  return r.n;
}

export async function getSetting(db, key) {
  const r = await db.prepare("SELECT value FROM settings WHERE key = ?").bind(key).first();
  return r ? r.value : null;
}
// The pages' version: a visitor's kept page (src/index.js) is for one
// version only, so a change makes every kept page stale at once
export async function pagesChanged(env) {
  if (!(Number(env.PAGE_CACHE_SECONDS) > 0)) return;
  await env.DB.prepare("INSERT INTO settings (key, value) VALUES ('page_v', '1') ON CONFLICT(key) DO UPDATE SET value = CAST(CAST(value AS INTEGER) + 1 AS TEXT)").run();
}
export async function putSetting(db, key, value) {
  await db.prepare("INSERT INTO settings (key, value) VALUES (?, ?) ON CONFLICT(key) DO UPDATE SET value = excluded.value").bind(key, value).run();
}
