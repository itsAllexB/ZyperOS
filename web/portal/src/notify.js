// Updates: what a person hears when something they care about moves. Each
// becomes a row (the bell lists them), then goes out the way the person
// signs in: a Discord message from Zyper, or an email.
import { html, redirect } from "./http.js";
import { timeTag } from "./when.js";
import { currentPerson } from "./auth/session.js";
import { page } from "./pages/layout.js";
import { now } from "./db.js";

// to: 'reporter' | 'followers' | 'claimers' | a person id | an array of those.
// The person whose action it was is not told about it.
export async function notify(env, ctx, requestId, text, { to = "followers", actor = 0, origin = false } = {}) {
  const db = env.DB, ids = new Set();
  for (const t of [].concat(to)) {
    let rows = [];
    if (t === "reporter") rows = (await db.prepare("SELECT person_id AS id FROM requests WHERE id = ? AND person_id IS NOT NULL").bind(requestId).all()).results;
    else if (t === "followers") rows = (await db.prepare("SELECT person_id AS id FROM follows WHERE request_id = ?").bind(requestId).all()).results;
    else if (t === "claimers") rows = (await db.prepare("SELECT person_id AS id FROM claim_people WHERE request_id = ?").bind(requestId).all()).results;
    else if (typeof t === "number") rows = [{ id: t }];
    rows.forEach(r => ids.add(r.id));
  }
  ids.delete(actor);
  // A reporter with no Board account, whose post is linked to their Discord
  // account (Zyper's forms, the imports): a DM with the link, and how to
  // follow it or stop these, only for the steps that pass origin (Accepted,
  // Closed, Merged, Ready to test, Released: the maintainers' and the
  // releases' own words, never another person's name)
  if (origin) {
    const o = await db.prepare("SELECT origin_id FROM requests WHERE id = ? AND person_id IS NULL AND origin_provider = 'discord'").bind(requestId).first();
    if (o && /^\d{15,25}$/.test(String(o.origin_id)) && env.DISCORD_TOKEN) {
      const link = `${env.ORIGIN}/board/${requestId}`;
      ctx.waitUntil(discordMessage(env, String(o.origin_id), `${plain(text)}\n${link}\nSign in to the Board with Discord to follow it, or to turn these messages off: ${env.ORIGIN}/board/signin`).catch(() => {}));
    }
  }
  if (!ids.size) return [];
  const t = now();
  await db.batch([...ids].map(id => db.prepare("INSERT INTO updates (person_id, request_id, text, created_at) SELECT ?, ?, ?, ? FROM people WHERE id = ? AND deleted_at IS NULL")
    .bind(id, requestId, text, t, id)));
  ctx.waitUntil(deliver(env, [...ids]).catch(() => {}));
  return [...ids];
}

// How a person hears about what they follow, in words
export async function heardBy(db, personId) {
  const p = await db.prepare(`SELECT p.email, p.notify, (SELECT 1 FROM identities WHERE person_id = p.id AND provider = 'discord') AS discord
    FROM people p WHERE p.id = ?`).bind(personId).first();
  if (!p || !p.notify) return null;
  return p.discord ? "a Discord message from Zyper" : p.email ? "an email" : null;
}

const short = (s, n) => (s.length > n ? s.slice(0, n - 1).trimEnd() + "…" : s);

// Send each person's unsent updates once. A message that cannot go (no email,
// Discord refuses, messages off) stays on the bell and is never tried again.
export async function deliver(env, personIds) {
  const db = env.DB;
  for (const pid of personIds) {
    const rows = (await db.prepare(`SELECT u.id, u.text, u.request_id, r.title FROM updates u LEFT JOIN requests r ON r.id = u.request_id
      WHERE u.person_id = ? AND u.sent = 0 ORDER BY u.id`).bind(pid).all()).results;
    if (!rows.length) continue;
    await db.prepare(`UPDATE updates SET sent = 1 WHERE person_id = ? AND id IN (${rows.map(() => "?").join(",")})`).bind(pid, ...rows.map(r => r.id)).run();
    const p = await db.prepare(`SELECT p.email, p.notify, p.blocked,
        (SELECT provider_id FROM identities WHERE person_id = p.id AND provider = 'discord') AS discord
      FROM people p WHERE p.id = ? AND p.deleted_at IS NULL`).bind(pid).first();
    if (!p || !p.notify || p.blocked) continue;
    for (const u of rows) {
      const link = `${env.ORIGIN}/board/${u.request_id}`;
      try {
        if (p.discord) await discordMessage(env, p.discord, `${plain(u.text)}\n${link}`);
        // Email only when it is on (SEND_EMAIL): the free plan emails only verified addresses
        else if (p.email && env.SEND_EMAIL === "on") await env.EMAIL.send({
          to: p.email, from: { email: "board@zyperos.com", name: "ZyperOS Board" },
          subject: `#${u.request_id} ${short(u.title || "", 60)}: ${short(u.text.replace(/\.\s.*$/, "").replace(/\.$/, ""), 70)}`,
          text: `${u.text}

${u.title || ""}
${link}

To stop these messages: ${env.ORIGIN}/board/me
`,
          html: String(html`<p>${u.text}</p><p><a href="${link}">#${u.request_id} ${u.title || ""}</a></p><p style="color:#5a5d5a;font-size:13px">To stop these messages: <a href="${env.ORIGIN + "/board/me"}">your page on the board</a>.</p>`),
        });
      } catch {}
    }
  }
}

// Names are people's own text: in Zyper's messages they stay plain, never a link
const plain = s => s.replace(/[\\*_~`|>[\]()#-]/g, c => "\\" + c).replace(/:\/\//g, ":​//").replace(/\b(www)\./gi, "$1​.");

async function discordMessage(env, userId, content) {
  const h = { Authorization: "Bot " + env.DISCORD_TOKEN, "content-type": "application/json" };
  const signal = () => AbortSignal.timeout(Number(env.DISCORD_TIMEOUT_MS) || 5000);
  const ch = await fetch("https://discord.com/api/v10/users/@me/channels", { method: "POST", headers: h, body: JSON.stringify({ recipient_id: userId }), signal: signal() });
  if (!ch.ok) return;
  const { id } = await ch.json();
  await fetch(`https://discord.com/api/v10/channels/${id}/messages`, { method: "POST", headers: h, body: JSON.stringify({ content, allowed_mentions: { parse: [] } }), signal: signal() });
}

export async function updatesPage(req, env) {
  const p = await currentPerson(req, env);
  if (!p) return redirect("/board/signin?return=%2Fboard%2Fupdates");
  const rows = (await env.DB.prepare(`SELECT u.text, u.created_at, u.seen, u.request_id, r.title FROM updates u LEFT JOIN requests r ON r.id = u.request_id
    WHERE u.person_id = ? ORDER BY u.id DESC LIMIT 100`).bind(p.id).all()).results;
  await env.DB.prepare("UPDATE updates SET seen = 1 WHERE person_id = ? AND seen = 0").bind(p.id).run();
  return page({ title: "Updates", person: { ...p, unread: 0 }, body: html`<h1>Updates</h1>
${rows.length ? html`<ul class="upd">${rows.map(u => html`<li class="${u.seen ? "" : "unseen"}"><a href="${`/board/${u.request_id}`}"><b>${u.text}</b><span>#${u.request_id} ${u.title || ""} · ${timeTag(u.created_at)}</span></a></li>`)}</ul>`
  : html`<p class="sub">Nothing yet. You hear here when something you follow moves.</p>`}` });
}
