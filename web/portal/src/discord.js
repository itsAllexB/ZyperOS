// Zyper on Discord: one rank role and one season role at most from the
// Board, shout-outs for big moments in #general, the release's thank-you,
// and the welcome post. Nothing here may stop the Board: every call is
// best-effort, and with no DISCORD_GUILD_ID (the try-out) it does nothing.
import { html, done } from "./http.js";
import { now } from "./db.js";
import { currentPerson } from "./auth/session.js";
import { page, notFound } from "./pages/layout.js";

const DAY = 86400000;
// The ranks that get a role (Pup and Barker stay off the member list)
const ROLES = [["Fetcher", 0x8fa3b0], ["Tracker", 0x6fc2e8], ["Guard Dog", 0xc8f24a], ["Pack Leader", 0xf0b232]];
const SEASON = ["Top of the season", 0xffd166];

async function api(env, method, path, body) {
  try {
    // A slow Discord must not hold the Board: give up after a few seconds
    const r = await fetch("https://discord.com/api/v10" + path, { method, headers: { Authorization: "Bot " + env.DISCORD_TOKEN, "content-type": "application/json" },
      body: body ? JSON.stringify(body) : undefined, signal: AbortSignal.timeout(Number(env.DISCORD_TIMEOUT_MS) || 5000) });
    if (!r.ok) return null;
    return r.status === 204 ? {} : await r.json().catch(() => ({}));
  } catch { return null; }
}
const ready = env => !!(env.DISCORD_GUILD_ID && env.DISCORD_TOKEN);
const getSetting = async (db, k) => { const r = await db.prepare("SELECT value FROM settings WHERE key = ?").bind(k).first(); return r ? JSON.parse(r.value) : null; };
const putSetting = (db, k, v) => db.prepare("INSERT INTO settings (key, value) VALUES (?, ?) ON CONFLICT(key) DO UPDATE SET value = excluded.value").bind(k, JSON.stringify(v)).run();
const discordId = async (db, personId) => { const r = await db.prepare("SELECT provider_id FROM identities WHERE person_id = ? AND provider = 'discord'").bind(personId).first(); return r ? r.provider_id : null; };
// A person's name in Zyper's words: plain text, never a ping or a link
export const safe = s => String(s).replace(/[\\*_~`|>[\]()#]/g, c => "\\" + c).replace(/@/g, "@​").replace(/:\/\//g, ":​//");

// Once, by a maintainer: the four rank roles and the season role
export async function makeRoles(env) {
  if (!ready(env)) return null;
  const g = env.DISCORD_GUILD_ID;
  const have = await api(env, "GET", `/guilds/${g}/roles`);
  if (!have) return null;
  const map = (await getSetting(env.DB, "discord_roles")) || {};
  const byName = Object.fromEntries(have.map(r => [r.name, r.id])), ids = new Set(have.map(r => r.id));
  for (const [name, color] of ROLES) {
    if (map[name] && ids.has(map[name])) continue;
    map[name] = byName[name] || (await api(env, "POST", `/guilds/${g}/roles`, { name, color, hoist: true, mentionable: false, permissions: "0" }) || {}).id;
  }
  if (!(map.season && ids.has(map.season))) map.season = byName[SEASON[0]] || (await api(env, "POST", `/guilds/${g}/roles`, { name: SEASON[0], color: SEASON[1], hoist: false, mentionable: false, permissions: "0" }) || {}).id;
  await putSetting(env.DB, "discord_roles", map);
  return map;
}

// The person's rank role, and only it; none at all when blocked or deleted
export async function syncRole(env, ctx, personId) {
  if (!ready(env)) return;
  const db = env.DB, g = env.DISCORD_GUILD_ID;
  const map = await getSetting(db, "discord_roles");
  const did = await discordId(db, personId);
  if (!map || !did) return;
  const p = await db.prepare("SELECT blocked, deleted_at, rank_role FROM people WHERE id = ?").bind(personId).first();
  const member = await api(env, "GET", `/guilds/${g}/members/${did}`);
  if (!member || !p) return;
  const gone = p.blocked || p.deleted_at;
  const want = !gone && map[p.rank_role] ? map[p.rank_role] : null;
  const ours = ROLES.map(([n]) => map[n]).filter(Boolean).concat(gone && map.season ? [map.season] : []);
  for (const id of ours) if (id !== want && member.roles.includes(id)) await api(env, "DELETE", `/guilds/${g}/members/${did}/roles/${id}`);
  if (want && !member.roles.includes(want)) await api(env, "PUT", `/guilds/${g}/members/${did}/roles/${want}`);
}

// A shout-out waits in shouts until it goes; one for each (kind, ref)
export async function queueShout(env, ctx, personId, kind, ref, text) {
  await env.DB.prepare("INSERT OR IGNORE INTO shouts (person_id, kind, ref, text, created_at) VALUES (?, ?, ?, ?, ?)")
    .bind(personId, kind, personId ? `${personId}:${ref}` : ref, text, now()).run();
  if (ctx && ctx.waitUntil && env.DISCORD_GENERAL_ID) ctx.waitUntil(deliverShouts(env).catch(() => {}));
}

// Send what waits: one a day for one person; never for someone who said no
// or is blocked (those are dropped: sent_at -1)
export async function deliverShouts(env) {
  if (!ready(env) || !env.DISCORD_GENERAL_ID) return;
  const db = env.DB;
  const rows = (await db.prepare("SELECT id, person_id, text FROM shouts WHERE sent_at IS NULL ORDER BY id LIMIT 20").all()).results;
  const busy = new Set();
  const back = id => db.prepare("UPDATE shouts SET sent_at = NULL WHERE id = ?").bind(id).run();
  for (const s of rows) {
    // Claimed first (sent_at 0: going), so two deliveries at once post it once
    if (!(await db.prepare("UPDATE shouts SET sent_at = 0 WHERE id = ? AND sent_at IS NULL RETURNING id").bind(s.id).first())) continue;
    let content, users;
    if (s.person_id) {
      const p = await db.prepare("SELECT name, blocked, deleted_at, shoutouts, seasoned_at FROM people WHERE id = ?").bind(s.person_id).first();
      if (!p || p.blocked || p.deleted_at || !p.shoutouts) { await db.prepare("UPDATE shouts SET sent_at = -1 WHERE id = ?").bind(s.id).run(); continue; }
      // A young account's moment waits until its bones count
      if (p.seasoned_at === null || p.seasoned_at > now()) { await back(s.id); continue; }
      const today = await db.prepare("SELECT 1 FROM shouts WHERE person_id = ? AND id != ? AND (sent_at > ? OR sent_at = 0)").bind(s.person_id, s.id, now() - DAY).first();
      if (today || busy.has(s.person_id)) { await back(s.id); continue; }
      const did = await discordId(db, s.person_id);
      content = `${did ? `<@${did}>` : `**${safe(p.name)}**`}${s.text.startsWith("'s") ? "" : " "}${s.text}`;
      users = did ? [did] : [];
      busy.add(s.person_id);
    } else {
      content = s.text;
      users = [...new Set([...s.text.matchAll(/<@(\w+)>/g)].map(m => m[1]))].slice(0, 100);
    }
    // flags 4: no link previews
    const sent = await api(env, "POST", `/channels/${env.DISCORD_GENERAL_ID}/messages`, { content, allowed_mentions: { users }, flags: 4 });
    if (sent) await db.prepare("UPDATE shouts SET sent_at = ? WHERE id = ?").bind(now(), s.id).run();
    else await back(s.id);
  }
}

// The Discord Moderator role (DISCORD_MOD_ROLE names it; "Moderator" by
// default): a person with it is a Board moderator. Asked again daily.
export async function refreshMod(env, personId) {
  if (!ready(env)) return;
  const db = env.DB, did = await discordId(db, personId);
  let isMod = 0;
  if (did) {
    const roles = await api(env, "GET", `/guilds/${env.DISCORD_GUILD_ID}/roles`);
    if (!Array.isArray(roles)) return;
    const want = roles.find(r => r.name === (env.DISCORD_MOD_ROLE || "Moderator"));
    // Not in the server (or no such role): not a moderator
    const member = want && await api(env, "GET", `/guilds/${env.DISCORD_GUILD_ID}/members/${did}`);
    isMod = want && member && Array.isArray(member.roles) && member.roles.includes(want.id) ? 1 : 0;
  }
  await db.prepare("UPDATE people SET is_mod = ?, mod_checked_at = ? WHERE id = ?").bind(isMod, now(), personId).run();
}

export const seasonRoles = async env => (await getSetting(env.DB, "season_holders")) || [];

// How many people are in Zyper's server, for the README's numbers
// (src/readme.js); null without a server set, or when Discord does not answer
export async function memberCount(env) {
  if (!ready(env)) return null;
  const g = await api(env, "GET", `/guilds/${env.DISCORD_GUILD_ID}?with_counts=true`);
  const n = g && g.approximate_member_count;
  return Number.isInteger(n) && n >= 0 ? n : null;
}

// A final release: the thank-you post, and the season role to its top 3
export async function releaseThanks(env, ctx, version, thanks) {
  const db = env.DB;
  const named = [];
  for (const t of thanks) {
    const p = await db.prepare("SELECT shoutouts FROM people WHERE id = ?").bind(t.id).first();
    if (!p || !p.shoutouts) continue;
    const did = await discordId(db, t.id);
    named.push({ id: t.id, did, who: did ? `<@${did}>` : `**${safe(t.name)}**` });
  }
  const list = xs => xs.length <= 1 ? xs.join("") : `${xs.slice(0, -1).join(", ")} and ${xs.at(-1)}`;
  const top = named.filter(n => thanks.slice(0, 3).some(t => t.id === n.id));
  if (thanks.length) {
    const text = `**${version} is out!** Thanks to the ${thanks.length === 1 ? "person" : `${thanks.length} people`} who helped this season: ${list(named.slice(0, 60).map(n => n.who))}${named.length > 60 ? ` and ${named.length - 60} more` : ""}.`
      + (top.length ? ` The top ${top.length} took the Gold Ball: ${list(top.map(n => n.who))}.` : "") + " The next season starts now.";
    await queueShout(env, ctx, null, "release", version, text);
  }
  // The season role moves: off last season's top 3, onto this one's
  const map = await getSetting(db, "discord_roles");
  if (!ready(env) || !map || !map.season) return;
  const g = env.DISCORD_GUILD_ID;
  await api(env, "PATCH", `/guilds/${g}/roles/${map.season}`, { name: `Top of ${version}` });
  const before = await seasonRoles(env);
  const after = (await Promise.all(thanks.slice(0, 3).map(t => discordId(db, t.id)))).filter(Boolean);
  for (const d of before) if (!after.includes(d)) await api(env, "DELETE", `/guilds/${g}/members/${d}/roles/${map.season}`);
  for (const d of after) await api(env, "PUT", `/guilds/${g}/members/${d}/roles/${map.season}`);
  await putSetting(db, "season_holders", after);
}

export const WELCOME = origin => `**Welcome to ZyperOS!** Here is where things are.

**Bugs and ideas:** ${origin}/board
Post a bug or an idea, vote for what should come next, and follow it to the release. Sign in with Discord: your bones and your rank show here too.

**Test builds:** each rc's tests are on the Board. The Tester role hears about new ones.

**On the handheld:** MENU › About › Report a Bug shows a code for your phone. It fills in the form for you.

**Help and chat:** #general.`;

// The maintainers' page: make the roles, post the welcome
export async function discordPage(req, env) {
  const p = await currentPerson(req, env);
  if (!p || !p.roles.has("maint")) return notFound();
  const map = await getSetting(env.DB, "discord_roles");
  const waiting = (await env.DB.prepare("SELECT COUNT(*) AS n FROM shouts WHERE sent_at IS NULL").first()).n;
  return page({ title: "Discord", person: p, crumb: "Discord", body: html`<h1>Zyper on Discord</h1>
${ready(env) ? "" : html`<p class="sub">This Board has no Discord server set, so nothing here goes to Discord.</p>`}
<section class="box"><h2>Roles</h2><p class="small">${map ? `Made: ${ROLES.map(r => r[0]).join(", ")}, and the season role.` : "Not made yet."} Zyper gives one rank role from Fetcher up, and the season role to the season's top 3. Zyper's own role must sit above them in Server Settings, Roles.</p>
<form method="post" action="/board/discord/roles"><button class="btn${map ? "" : " pri"}">${map ? "Check the roles" : "Make the roles"}</button></form></section>
<section class="box"><h2>The welcome post</h2><p class="small">Zyper posts it in the channel you name and pins it.</p><pre class="welcome">${WELCOME(env.ORIGIN)}</pre>
<form method="post" action="/board/discord/welcome" class="row2"><label for="ch">Channel id</label><input id="ch" name="channel" inputmode="numeric" pattern="[0-9]{17,20}" required><button class="btn">Post and pin it</button></form></section>
<p class="small">${waiting === 1 ? "1 shout-out waits" : `${waiting} shout-outs wait`} (one a day for each person).</p>` });
}
export async function makeRolesRoute(req, env) {
  const p = await currentPerson(req, env);
  if (!p || !p.roles.has("maint")) return notFound();
  await makeRoles(env);
  return done("/board/discord", "saved");
}
export async function welcomeRoute(req, env) {
  const p = await currentPerson(req, env);
  if (!p || !p.roles.has("maint")) return notFound();
  const ch = String((await req.formData()).get("channel") || "");
  if (ready(env) && /^\d{17,20}$/.test(ch)) {
    const m = await api(env, "POST", `/channels/${ch}/messages`, { content: WELCOME(env.ORIGIN), allowed_mentions: { parse: [] } });
    if (m && m.id) await api(env, "PUT", `/channels/${ch}/pins/${m.id}`);
  }
  return done("/board/discord", "saved");
}

// A post waiting for review: one line in the staff channel (DISCORD_REVIEW_ID,
// #mod-log), no pings, with the link to the review. Quiet without a channel.
const KINDS = { bug: "bug", idea: "idea" };
// What waits for review: #mod-log hears of a post (or an outside pull
// request) only once it has waited an hour with no moderator (a maintainer,
// for pull requests) opening the review page since it came in; once each.
// The cron runs it every 15 minutes.
const HOUR = 3600000;
export async function tellPending(env) {
  if (!env.DISCORD_REVIEW_ID || !env.DISCORD_TOKEN) return;
  const db = env.DB, t = now();
  const seen = Number((await db.prepare("SELECT value FROM settings WHERE key = 'inbox_seen_at'").first() || {}).value || 0);
  const prSeen = Number((await db.prepare("SELECT value FROM settings WHERE key = 'prs_seen_at'").first() || {}).value || 0);
  const posts = (await db.prepare(`SELECT r.id, r.kind, r.title, r.handheld, COALESCE(p.name, r.origin_name, 'someone') AS who FROM requests r LEFT JOIN people p ON p.id = r.person_id
    WHERE r.status = 'new' AND r.review_told_at IS NULL AND r.created_at <= ? AND r.created_at > ? ORDER BY r.created_at LIMIT 20`).bind(t - HOUR, seen).all()).results;
  const prs = (await db.prepare(`SELECT number, title, author_login FROM unlinked_prs WHERE dismissed = 0 AND told_at IS NULL AND created_at <= ? AND created_at > ? ORDER BY created_at LIMIT 20`)
    .bind(t - HOUR, prSeen).all()).results;
  if (!posts.length && !prs.length) return;
  const lines = [];
  if (posts.length) lines.push(`${posts.length === 1 ? "1 post waits" : `${posts.length} posts wait`} for review for over an hour:`,
    ...posts.map(r => `- ${KINDS[r.kind] || "post"}: **${safe(r.title)}** (${safe(r.handheld || "Every handheld")}) by ${safe(r.who)}`));
  if (prs.length) lines.push(`${prs.length === 1 ? "1 pull request without a Board item waits" : `${prs.length} pull requests without a Board item wait`} for over an hour:`,
    ...prs.map(x => `- #${x.number} ${safe(x.title || "")} by ${safe(x.author_login || "someone")}`));
  lines.push(`${env.ORIGIN || "https://zyperos.com"}/board/inbox`);
  await api(env, "POST", `/channels/${env.DISCORD_REVIEW_ID}/messages`, { content: lines.join("\n").slice(0, 1900), allowed_mentions: { parse: [] }, flags: 4 });
  await db.batch([...posts.map(r => db.prepare("UPDATE requests SET review_told_at = ? WHERE id = ?").bind(t, r.id)),
    ...prs.map(x => db.prepare("UPDATE unlinked_prs SET told_at = ? WHERE number = ?").bind(t, x.number))]);
}
// A moderator opened the review page: what came in before is checked
export async function inboxSeen(env, maint) {
  const t = String(now());
  await env.DB.batch([env.DB.prepare("INSERT INTO settings (key, value) VALUES ('inbox_seen_at', ?) ON CONFLICT(key) DO UPDATE SET value = excluded.value").bind(t),
    ...(maint ? [env.DB.prepare("INSERT INTO settings (key, value) VALUES ('prs_seen_at', ?) ON CONFLICT(key) DO UPDATE SET value = excluded.value").bind(t)] : [])]);
}

