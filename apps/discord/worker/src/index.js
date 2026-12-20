// Zyper, the ZyperOS Discord bot, as a Cloudflare Worker.
//
// Discord sends every slash command here as an HTTP POST (the application's
// Interactions Endpoint URL), signed with the application's Ed25519 key; the
// Worker checks the signature and answers. No gateway connection and no
// server: the Worker runs only when someone uses a command, and once a week
// on its cron to open the "What are you playing?" thread and to tell the
// moderators how many members picked each onboarding answer.
//
// Secrets (wrangler secret put): DISCORD_TOKEN, the bot's token, used to post
// bug reports and the weekly posts. Vars (wrangler.toml): PUBLIC_KEY,
// GUILD_ID, the channel ids.

import { ANSWERS, LINKS } from "./answers.js";

const API = "https://discord.com/api/v10";
const REPO = "tarikbc/ZyperOS";
const LIME = 0xbef23c;

// Interaction and response types
const PING = 1, COMMAND = 2, MODAL_SUBMIT = 5;
const PONG = 1, MESSAGE = 4, MODAL = 9;
const BOARD_NEW = "https://zyperos.com/board/new?kind=";
const EPHEMERAL = 1 << 6;

export default {
  async fetch(request, env) {
    if (request.method !== "POST") return new Response("Zyper is here.", { status: 200 });
    const body = await request.text();
    if (!(await verified(request, body, env.PUBLIC_KEY))) return new Response("bad signature", { status: 401 });
    const it = JSON.parse(body);
    if (it.type === PING) return json({ type: PONG });
    if (it.type === COMMAND) return command(it, env);
    if (it.type === MODAL_SUBMIT) return posted(it, env);
    return json({ type: MESSAGE, data: { content: "I don't know that one yet.", flags: EPHEMERAL } });
  },

  // Mondays: a fresh "What are you playing?" thread, and the onboarding
  // answers in #mod-log. One failing doesn't stop the other; both are reported
  async scheduled(event, env) {
    const jobs = await Promise.allSettled([playingThread(env), onboardingCounts(env)]);
    const failed = jobs.filter((j) => j.status === "rejected").map((j) => j.reason);
    if (failed.length) throw new AggregateError(failed, "weekly posts failed");
  },
};

async function playingThread(env) {
  const week = new Date().toISOString().slice(0, 10);
  const msg = await discord(env, "POST", `/channels/${env.PLAYING_CHANNEL}/messages`, {
    content: "What are you playing this week? Share the game, the system, your handheld, and a screenshot if you have one.",
  });
  await discord(env, "POST", `/channels/${env.PLAYING_CHANNEL}/messages/${msg.id}/threads`, {
    name: `What are you playing? Week of ${week}`, auto_archive_duration: 10080,
  });
}

// How many members hold each onboarding answer's role (the handheld, and the
// hidden "from: ..." roles of "How did you find ZyperOS?"), read from the
// server's own onboarding questions; the same numbers as apps/discord/members.py.
// Listing the members needs the bot's Server Members Intent.
async function onboardingCounts(env) {
  const onboarding = await discord(env, "GET", `/guilds/${env.GUILD_ID}/onboarding`);
  const members = [];
  for (let after = "0"; ;) {
    const page = await discord(env, "GET", `/guilds/${env.GUILD_ID}/members?limit=1000&after=${after}`);
    members.push(...page);
    if (page.length < 1000) break;
    after = page.at(-1).user.id;
  }
  const people = members.filter((m) => !m.user.bot);
  const holds = (m, roleIds) => roleIds.some((r) => m.roles.includes(r));
  const lines = [`**Onboarding answers, ${new Date().toISOString().slice(0, 10)}** (${people.length} members)`];
  for (const p of onboarding.prompts) {
    lines.push("", `**${p.title}**`);
    for (const o of p.options) lines.push(`${o.title}: ${people.filter((m) => holds(m, o.role_ids)).length}`);
    const any = p.options.flatMap((o) => o.role_ids);
    lines.push(`None of these: ${people.filter((m) => !holds(m, any)).length}`);
  }
  await discord(env, "POST", `/channels/${env.MODLOG_CHANNEL}/messages`, {
    content: lines.join("\n"), allowed_mentions: { parse: [] },
  });
}

async function command(it, env) {
  const name = it.data.name;
  if (ANSWERS[name]) return embed(ANSWERS[name]);
  if (name === "links") return embed(LINKS);
  if (name === "version") return version();
  // /bug and /idea: a form that goes straight to the Board's review (BOARD,
  // the Board's DiscordPosts entrypoint); without the binding, the links
  if ((name === "bug" || name === "idea") && env.BOARD) return form(name);
  // Bugs and ideas live on the ZyperOS Board: post, vote, and follow it to the release
  if (name === "bug" || name === "idea") return json({ type: MESSAGE, data: {
    content: "**Bugs and ideas live on the ZyperOS Board.** Post yours, vote for the ones you want, and follow each one to its release.",
    components: [{ type: 1, components: [{ type: 2, style: 5, label: "Report a bug", url: BOARD_NEW + "bug" }, { type: 2, style: 5, label: "Suggest an idea", url: BOARD_NEW + "idea" }] }],
    flags: EPHEMERAL } });
  return json({ type: MESSAGE, data: { content: "I don't know that one yet.", flags: EPHEMERAL } });
}

// The form: a title, what happened or what you'd like, and the handheld
function form(kind) {
  const bug = kind === "bug";
  const field = (id, label, style, max, required, placeholder) =>
    ({ type: 1, components: [{ type: 4, custom_id: id, label, style, max_length: max, required, placeholder }] });
  return json({ type: MODAL, data: {
    custom_id: `post:${kind}`, title: bug ? "Report a bug" : "Suggest an idea",
    components: [
      field("title", "Title (any language)", 1, 120, true, bug ? "Wi-Fi drops after sleep" : "A favorites shelf for each system"),
      field("body", bug ? "What happened, and how to make it happen" : "What you'd like, and why", 2, 2000, true,
            bug ? "The steps, what you expected, the version (MENU > About)" : "How it would work for you"),
      field("handheld", "Handheld (optional)", 1, 60, false, "GKD Pixel 2, R36S, TrimUI Brick..."),
    ],
  } });
}

// The form, sent: it waits for review on the Board, and the answer is only theirs
async function posted(it, env) {
  const kind = String(it.data.custom_id || "").replace(/^post:/, "");
  const said = Object.fromEntries((it.data.components || []).flatMap((row) => row.components || []).map((c) => [c.custom_id, c.value || ""]));
  const user = (it.member && it.member.user) || it.user || {};
  const reply = (content) => json({ type: MESSAGE, data: { content, flags: EPHEMERAL, allowed_mentions: { parse: [] } } });
  if (!env.BOARD || (kind !== "bug" && kind !== "idea")) return reply("I couldn't send that one. Post it on the Board instead: " + BOARD_NEW + (kind === "bug" ? "bug" : "idea"));
  let r;
  try {
    r = await env.BOARD.post({ kind, title: said.title, body: said.body, handheld: said.handheld,
                               user: { id: user.id, name: user.global_name || user.username } });
  } catch {
    return reply("The Board didn't answer just now. Try again in a minute, or post it on " + BOARD_NEW + kind);
  }
  if (!r || r.error) return reply((r && r.error) || "That didn't go through.");
  return reply(`Got it!! Your ${kind} gets a quick look, then it's on the Board for everyone to vote: ${r.url}\n` +
               "Sign in there with Discord to follow it and hear when it moves.");
}

function embed(a) {
  return json({
    type: MESSAGE,
    data: {
      embeds: [{ title: a.title, description: a.text, color: LIME, url: a.url,
                 footer: { text: "Zyper · zyperos.com" } }],
      allowed_mentions: { parse: [] },
    },
  });
}

// The newest release, from GitHub, cached for ten minutes
async function version() {
  const cache = caches.default, key = new Request("https://zyper.cache/latest");
  let rel = await cache.match(key).then((r) => r && r.json());
  if (!rel) {
    const r = await fetch(`https://api.github.com/repos/${REPO}/releases/latest`,
                          { headers: { "User-Agent": "zyper-bot", Accept: "application/vnd.github+json" } });
    if (!r.ok) return embed({ title: "Latest release", text: "GitHub didn't answer just now.", url: LINKS.releases });
    const j = await r.json();
    rel = { tag: j.tag_name, name: j.name, url: j.html_url, at: j.published_at };
    await cache.put(key, new Response(JSON.stringify(rel), { headers: { "Cache-Control": "max-age=600" } }));
  }
  const day = Math.floor(Date.parse(rel.at) / 1000);
  return embed({
    title: rel.name || `ZyperOS ${rel.tag}`, url: rel.url,
    text: `The newest ZyperOS is **${rel.tag}**, out <t:${day}:R>.\n\n` +
          `On your handheld: **MENU > System Update** gets it over Wi-Fi, or **Update ZyperOS** on the File Transfer page over the USB cable.\n` +
          `New card: ZyperOS Installer, from ${rel.url}`,
  });
}

async function discord(env, method, path, body) {
  const r = await fetch(API + path, {
    method, body: body ? JSON.stringify(body) : undefined,
    headers: { Authorization: `Bot ${env.DISCORD_TOKEN}`, "Content-Type": "application/json",
               "User-Agent": "DiscordBot (https://zyperos.com, 1.0)" },
  });
  if (!r.ok) throw new Error(`${method} ${path}: ${r.status} ${await r.text()}`);
  return r.status === 204 ? null : r.json();
}

async function verified(request, body, publicKey) {
  const sig = request.headers.get("X-Signature-Ed25519"), ts = request.headers.get("X-Signature-Timestamp");
  if (!sig || !ts) return false;
  const hex = (s) => new Uint8Array(s.match(/../g).map((b) => parseInt(b, 16)));
  try {
    const key = await crypto.subtle.importKey("raw", hex(publicKey), { name: "Ed25519" }, false, ["verify"]);
    return await crypto.subtle.verify("Ed25519", key, hex(sig), new TextEncoder().encode(ts + body));
  } catch {
    return false;
  }
}

const json = (o) => new Response(JSON.stringify(o), { headers: { "Content-Type": "application/json" } });
