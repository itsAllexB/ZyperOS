// Logs from a handheld's Report a Bug, sent with Wi-Fi on and no sign-in:
// the Download logs file (.tar.gz) and nothing else, read through the same
// checks as any log; 10 an hour and 40 a day from one address (testers on
// one Wi-Fi share it); 500 waiting at
// most. The answer is a ticket the QR code carries; the report sent with it
// takes the logs as the reporter's own, once, within the hour. File
// Transfer's page sends the same file from a computer, for a handheld with no
// way out of its own (Report a Bug saved it on the card): the page is the
// handheld's own address, so the answers carry CORS, for any origin, as
// nothing here rests on a cookie or on who asks.
import { now, addEvent } from "./db.js";
import { en } from "./i18n.js";
import { randomToken, sha256 } from "./auth/session.js";
import { archiveProblem } from "./scrub.js";
import { DAY_SQL, dayBinds } from "./media.js";

const MAX = 10 * 1024 * 1024, HOUR = 3600000, PER_HOUR = 10, PER_DAY = 40, WAITING = 500;
const ALPHABET = "abcdefghjkmnpqrstuvwxyz23456789";
export const TICKET = /^[a-z2-9]{10}$/;
const CORS = { "access-control-allow-origin": "*", "access-control-allow-methods": "POST", "access-control-allow-headers": "content-type", "access-control-max-age": "86400" };
const text = (status, body) => new Response(body + "\n", { status, headers: { "content-type": "text/plain; charset=utf-8", "x-board": "1", ...CORS } });

// A browser's question before File Transfer's page posts the logs
export function ticketsPreflight() {
  return new Response(null, { status: 204, headers: { "x-board": "1", ...CORS } });
}

export async function postTicket(req, env) {
  const len = Number(req.headers.get("content-length") || 0);
  if (len > MAX) return text(413, "Logs can be 10 MB at most.");
  const ip = await sha256("ticket:" + (req.headers.get("CF-Connecting-IP") || "unknown"));
  // A cheap count first, so an address over its limits costs no reading (the INSERT below is the real check)
  const t0 = now();
  const c = await env.DB.prepare(`SELECT (SELECT COUNT(*) FROM tickets WHERE ip_hash = ?1 AND created_at > ?2) AS hour,
    (SELECT COUNT(*) FROM tickets WHERE ip_hash = ?1 AND created_at > ?3) AS day, (SELECT COUNT(*) FROM tickets WHERE request_id IS NULL AND report_id IS NULL) AS waiting`)
    .bind(ip, t0 - HOUR, t0 - 24 * HOUR).first();
  if (c.hour >= PER_HOUR || c.day >= PER_DAY) return text(429, "Too many logs from here. Try again later.");
  if (c.waiting >= WAITING) return text(503, "The Board is busy. Try again later.");
  // The bytes as they come, stopping past 10 MB whatever the request says its length is
  const bytes = await readCapped(req);
  if (!bytes) return text(413, "Logs can be 10 MB at most.");
  if (bytes[0] !== 0x1f || bytes[1] !== 0x8b) return text(400, "Send the Download logs file (.tar.gz).");
  const bad = await archiveProblem(bytes, "zyperos-logs.tar.gz");
  if (bad) return text(400, bad);
  const id = Array.from(crypto.getRandomValues(new Uint8Array(10)), b => ALPHABET[b % ALPHABET.length]).join("");
  const key = `t/${id}-${randomToken(8)}.tar.gz`;
  const t = now();
  // The limits and the ticket in one statement, so logs sent at once cannot pass them
  const took = await env.DB.prepare(`INSERT INTO tickets (id, key, size, ip_hash, created_at) SELECT ?1, ?2, ?3, ?4, ?5
    WHERE (SELECT COUNT(*) FROM tickets WHERE ip_hash = ?4 AND created_at > ?6) < ?7 AND (SELECT COUNT(*) FROM tickets WHERE ip_hash = ?4 AND created_at > ?8) < ?9
    AND (SELECT COUNT(*) FROM tickets WHERE request_id IS NULL AND report_id IS NULL) < ?10`).bind(id, key, bytes.length, ip, t, t - HOUR, PER_HOUR, t - 24 * HOUR, PER_DAY, WAITING).run();
  if (!took.meta.changes) {
    const w = await env.DB.prepare("SELECT COUNT(*) AS n FROM tickets WHERE request_id IS NULL AND report_id IS NULL").first();
    return w.n >= WAITING ? text(503, "The Board is busy. Try again later.") : text(429, "Too many logs from here. Try again later.");
  }
  try { await env.MEDIA.put(key, bytes, { httpMetadata: { contentType: "application/octet-stream" } }); }
  catch { await env.DB.prepare("DELETE FROM tickets WHERE id = ?").bind(id).run(); return text(500, "The logs did not save. Try again."); }
  return text(201, id);
}
async function readCapped(req) {
  if (!req.body) return new Uint8Array(0);
  const reader = req.body.getReader(), parts = [];
  let n = 0;
  for (;;) {
    const { value, done } = await reader.read();
    if (done) break;
    n += value.length;
    if (n > MAX) { try { await reader.cancel(); } catch {} return null; }
    parts.push(value);
  }
  const out = new Uint8Array(n); let o = 0;
  for (const p of parts) { out.set(p, o); o += p.length; }
  return out;
}

// The new report takes the ticket's logs: claimed in one statement, so twice is never
// The code on the handheld's screen is the claim: whoever scans it within the
// hour, once. 10 characters (about 50 bits) cannot be guessed; the logs'
// names of networks and accounts are already masked on the handheld.
export async function claimTicket(env, ticket, requestId, person) {
  if (!TICKET.test(String(ticket || ""))) return false;
  const personId = person.id;
  const row = await env.DB.prepare("UPDATE tickets SET request_id = ? WHERE id = ? AND request_id IS NULL AND report_id IS NULL AND created_at > ? RETURNING key, size")
    .bind(requestId, ticket, now() - HOUR).first();
  if (!row) return false;
  const undo = () => env.DB.prepare("UPDATE tickets SET request_id = NULL WHERE id = ?").bind(ticket).run();
  const o = await env.MEDIA.get(row.key);
  if (!o) { await undo(); return false; }
  const key = `l/${requestId}/${randomToken(12)}-zyperos-logs.tar.gz`;
  await env.MEDIA.put(key, await o.arrayBuffer(), { httpMetadata: { contentType: "application/octet-stream" } });
  // The claimer's day of uploads in the same INSERT, so reports sent at once cannot pass it
  const took = await env.DB.prepare(`INSERT INTO media (key, request_id, person_id, type, size, slot, kind, name, created_at)
    SELECT ?, ?, ?, 'application/octet-stream', ?, 100, 'log', 'zyperos-logs.tar.gz', ? WHERE 1${DAY_SQL}`)
    .bind(key, requestId, personId, row.size, now(), ...dayBinds(person, row.size)).run();
  if (!took.meta.changes) { await env.MEDIA.delete(key); await undo(); return false; }
  await env.MEDIA.delete(row.key);
  await addEvent(env.DB, requestId, en("Logs came from the handheld"), personId);
  return true;
}

// Daily: tickets nobody claimed within the hour go, with their logs
export async function expireTickets(env, t = now()) {
  const old = (await env.DB.prepare("SELECT id, key FROM tickets WHERE request_id IS NULL AND report_id IS NULL AND created_at < ?").bind(t - HOUR).all()).results;
  for (const r of old) { await env.MEDIA.delete(r.key); await env.DB.prepare("DELETE FROM tickets WHERE id = ?").bind(r.id).run(); }
}
