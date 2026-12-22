// Tips: Stripe takes the payment on its own page (site/tip/ links to it), and
// this keeps the thank-you: a name for the site's list and a role on Discord.
//
// Whose tip it is: before Stripe opens, start() puts a random secret in the
// payer's browser, in a cookie no script can read, and the payment carries
// only the secret's SHA-256 (client_reference_id). The thank-you page asks
// for the cookie, so its address says nothing and a copied one opens nothing.
//
// Nothing shows by itself: the person asks for it, then the repository's
// owner says yes. A tip works with none of this: no cookie, no page.
import { html, json, redirect, cookies, setCookie } from "./http.js";
import { now } from "./db.js";
import { randomToken, sha256, currentPerson } from "./auth/session.js";
import { gate } from "./auth/email.js";
import { page, notFound } from "./pages/layout.js";
import { zyper, zyperSide } from "./pages/zyper.js";
import { giveTreat, makeTreat, treatRole } from "./discord.js";
import { tr } from "./i18n.js";

// The page a payer sees has an address of its own. The role's stays under
// /board: it needs the Board's sign-in, whose cookie goes only there. The
// tip's cookie goes to both, so its path is the whole site.
export const THANKS = "/tips/thanks";
const COOKIE = "zb_tip", ROLE = "/board/tips/role";
// Nothing left to do: the browser forgets the secret, so the next person at it sees nothing
const DONE = setCookie(COOKIE, "", { maxAge: 0, path: "/" });
const SECRET = /^[\w-]{43}$/;
const DAY = 86400000;
const OPEN_FOR = 2 * DAY;          // how long the thank-you page can be answered
export const SHOW_FROM = 4;        // fewer tips to show than this: no list
const PROJECT = "zyperos-tip";     // the Payment Links' metadata; the Stripe account sells other things too
const NAME_MAX = 24, WORDS_MAX = 80;

// Never kept by a browser or a proxy, never framed, never in a search
const PRIVATE = { "cache-control": "no-store", "referrer-policy": "same-origin", "x-robots-tag": "noindex, nofollow", "content-security-policy": "frame-ancestors 'none'" };

// The tip page, as Stripe is about to open: the secret stays in the cookie,
// its fingerprint goes along with the payment. The same secret for a browser
// that has one: a tip paid in a tab opened earlier stays its own
export async function start(req) {
  const has = cookies(req)[COOKIE], token = SECRET.test(has || "") ? has : randomToken();
  return json({ ref: await sha256(token) }, 200, { ...PRIVATE, "set-cookie": setCookie(COOKIE, token, { maxAge: OPEN_FOR / 1000, path: "/" }) });
}

// --- Stripe's webhook ---

async function signed(req, env, body) {
  if (!env.STRIPE_WEBHOOK_SECRET) return false;
  const parts = (req.headers.get("Stripe-Signature") || "").split(",").map(p => p.trim().split("="));
  const t = (parts.find(([k]) => k === "t") || [])[1];
  if (!/^\d+$/.test(t || "") || Math.abs(now() / 1000 - Number(t)) > 300) return false;
  const k = await crypto.subtle.importKey("raw", new TextEncoder().encode(env.STRIPE_WEBHOOK_SECRET), { name: "HMAC", hash: "SHA-256" }, false, ["verify"]);
  const data = new TextEncoder().encode(`${t}.${body}`);
  for (const [name, v] of parts) {
    if (name !== "v1" || !/^[0-9a-f]{64}$/.test(v || "")) continue;
    if (await crypto.subtle.verify("HMAC", k, Uint8Array.from(v.match(/../g), h => parseInt(h, 16)), data)) return true;
  }
  return false;
}

const text = v => typeof v === "string" && v ? v : null;
export async function hook(req, env) {
  const body = await req.text();
  if (!(await signed(req, env, body))) return json({ error: "signature" }, 401);
  let e;
  try { e = JSON.parse(body); } catch { return json({ error: "body" }, 400); }
  const o = e && e.data && e.data.object;
  if (!o) return json({ ok: true });
  if (e.type === "checkout.session.completed" || e.type === "checkout.session.async_payment_succeeded") {
    // Pix can finish after the page does: only a paid one counts
    if (!o.metadata || o.metadata.project !== PROJECT || o.payment_status !== "paid" || !(o.amount_total > 0)) return json({ ok: true });
    const ref = /^[0-9a-f]{64}$/.test(o.client_reference_id || "") ? o.client_reference_id : null;
    // Stripe sends an event again when it is not sure: one row for a session
    await env.DB.prepare("INSERT OR IGNORE INTO tips (session_id, payment_id, customer_id, ref, amount, currency, monthly, paid_at) VALUES (?, ?, ?, ?, ?, ?, ?, ?)")
      .bind(String(o.id), text(o.payment_intent), o.mode === "subscription" ? text(o.customer) : null, ref, o.amount_total, String(o.currency).toLowerCase(), o.mode === "subscription" ? 1 : 0, now()).run();
  } else if ((e.type === "charge.refunded" && o.refunded === true) || e.type === "charge.dispute.created") {
    // A monthly tip is known by its customer. A dispute names no customer, so
    // the owner hides a disputed monthly one by hand
    await env.DB.prepare("UPDATE tips SET refunded_at = COALESCE(refunded_at, ?) WHERE payment_id = ? OR (monthly = 1 AND customer_id = ?)").bind(now(), text(o.payment_intent), text(o.customer)).run();
    await listChanged(env);
  }
  return json({ ok: true });
}

// --- The site's list ---

// Yen, won and dong have no smaller unit
const WHOLE = new Set(["jpy", "krw", "vnd", "clp"]);
export const major = (amount, currency) => WHOLE.has(currency) ? amount : amount / 100;
const listed = env => env.DB.prepare("SELECT amount, currency, monthly, paid_at, day_known, name, words FROM tips WHERE state = 'shown' AND refunded_at IS NULL ORDER BY paid_at DESC, id DESC LIMIT 10").all();

// Kept at Cloudflare for a minute, and a minute in a browser, so a crowd reads
// the database once a minute; a change here drops the copy nearest to it, the
// others end by themselves
const LATEST = env => new Request(`${env.ORIGIN || "https://zyperos.com"}/board/tips/latest.json`);
const keeps = env => Number(env.PAGE_CACHE_SECONDS) > 0;
export const listChanged = async env => { if (keeps(env)) await caches.default.delete(LATEST(env)); };

export async function latest(env) {
  const kept = keeps(env) && await caches.default.match(LATEST(env));
  if (kept) return new Response(kept.body, { headers: { "content-type": kept.headers.get("content-type"), "cache-control": "public, max-age=60", "x-board-cache": "hit" } });
  const rows = (await listed(env)).results;
  const tips = rows.length < SHOW_FROM ? [] : rows.map(r => ({ name: r.name, words: r.words || "", amount: major(r.amount, r.currency), currency: r.currency.toUpperCase(), monthly: !!r.monthly,
    day: r.day_known ? new Date(r.paid_at).toISOString().slice(0, 10) : null }));
  const res = json({ tips }, 200, { "cache-control": "public, max-age=60" });
  if (keeps(env)) await caches.default.put(LATEST(env), res.clone());
  return res;
}

// --- The thank-you page ---

const money = r => new Intl.NumberFormat("en", { style: "currency", currency: r.currency.toUpperCase(), minimumFractionDigits: 0 }).format(major(r.amount, r.currency));
// Letters as typed, without line breaks, controls or marks that turn text around
const clean = (v, max) => [...String(v || "").replace(/[\p{Cc}\p{Cf}\p{Zl}\p{Zp}]+/gu, " ").replace(/\s+/g, " ").trim()].slice(0, max).join("");
const card = (title, top, rest = "", status = 200, headers = {}) => page({ title, status, headers: { ...PRIVATE, ...headers }, body: gate(top, rest), board: false });

// This browser's own tip: the cookie's secret, never anything in the address
async function mine(req, env) {
  const token = cookies(req)[COOKIE];
  if (!SECRET.test(token || "")) return { held: false, tip: null };
  const tip = await env.DB.prepare("SELECT * FROM tips WHERE ref = ? AND paid_at > ? AND refunded_at IS NULL ORDER BY answered_at IS NOT NULL, id DESC LIMIT 1").bind(await sha256(token), now() - OPEN_FOR).first();
  return { held: true, tip };
}

const plainThanks = () => card(tr("Thank you"), html`${zyper()}<h1>${tr("Thank you")}</h1><p class="sub">${tr("If you left a tip, it arrived safely with Stripe. The page for your name and your Discord role opens only in the browser that paid.")}</p>`,
  html`<a class="btn full" href="https://zyperos.com/tip/">${tr("Back to ZyperOS")}</a>`);

export async function thanksPage(req, env, url) {
  const { held, tip } = await mine(req, env);
  if (!held) return plainThanks();
  if (!tip) {
    // Stripe's message is often a second behind the person
    const n = Math.min(Number(url.searchParams.get("n")) || 0, 9);
    if (n >= 8) return plainThanks();
    return card(tr("Thank you"), html`${zyper()}<h1>${tr("One moment")}</h1><p class="sub">${tr("Your tip is on its way from Stripe.")}</p>`, "", 200, { refresh: `2; url=${THANKS}?n=${n + 1}` });
  }
  return tip.answered_at ? answeredPage(tip) : formPage(tip, { offer: await treatRole(env) });
}

// Asked to show with no name: the same form again, with what was typed. The
// role is offered once it is made (the owner's page)
const formPage = (tip, f = {}) => card(tr("Thank you"), html`${zyperSide("fly")}<h1>${tr("Thank you. Really.")}</h1><p class="sub">${tr("Your tip of {amount} arrived.", { amount: money(tip) })}</p>`, html`<form class="tipform" method="post" action="${THANKS}">
${f.role !== undefined ? html`<p class="err" role="alert">${tr("Write a name to show your tip.")}</p>` : ""}
<div class="field"><label for="tn">${tr("Your name or nickname")} <span class="opt">${tr("Optional")}</span></label><input id="tn" name="name" maxlength="${NAME_MAX}" autocomplete="off"></div>
<div class="field"><label for="tw">${tr("A few words")} <span class="opt">${tr("Optional")}</span></label><input id="tw" name="words" maxlength="${WORDS_MAX}" autocomplete="off" value="${f.words || ""}"></div>
<ul class="checks tipchecks"><li><input type="checkbox" id="ts" name="show" value="1"${f.role !== undefined ? " checked" : ""}><label for="ts">${tr("Show my name, my words and {amount} on the tip page", { amount: money(tip) })}</label></li>
${f.offer ? html`<li><input type="checkbox" id="tr" name="role" value="1"${f.role ? " checked" : ""}><label for="tr">${tr("Give me the Treat Giver role on Discord")}</label></li>` : ""}</ul>
<button class="btn pri full">${tr("Send")}</button>
<p class="small">${tr("If you check nothing, your tip stays private.")}</p></form>`);

// Sent once: the update asks that nobody answered before
export async function sendThanks(req, env) {
  const { tip } = await mine(req, env);
  if (!tip) return redirect(THANKS);
  const f = await req.formData().catch(() => null);
  if (!f) return redirect(THANKS);
  const name = clean(f.get("name"), NAME_MAX), show = f.get("show") === "1", role = f.get("role") === "1";
  if (show && !name && !tip.answered_at) return formPage(tip, { words: clean(f.get("words"), WORDS_MAX), role, offer: await treatRole(env) });
  await env.DB.prepare("UPDATE tips SET answered_at = ?, name = ?, words = ?, state = ?, want_role = ? WHERE id = ? AND answered_at IS NULL")
    .bind(now(), show ? name : null, show ? clean(f.get("words"), WORDS_MAX) || null : null, show ? "asked" : "private", role ? 1 : 0, tip.id).run();
  return redirect(role ? ROLE : THANKS);
}

const answeredPage = tip => card(tr("Thank you"), html`${zyperSide("stand")}<h1>${tr("Got it. Thank you!")}</h1><p class="sub">${tip.state === "private" ? tr("Your tip stays private.") : tr("Your tip shows on the page after a quick check.")}</p>`,
  html`${tip.want_role && !tip.granted_at ? html`<a class="btn pri full" href="${ROLE}">${tr("Get the Discord role")}</a>` : ""}<a class="btn full" href="https://zyperos.com/tip/">${tr("Back to ZyperOS")}</a>`,
  200, tip.want_role && !tip.granted_at ? {} : { "set-cookie": DONE });

// The role goes to one Discord account for each payment, from the browser that paid
export async function rolePage(req, env) {
  const { tip } = await mine(req, env);
  if (!tip || !tip.want_role) return redirect(THANKS);
  const p = await currentPerson(req, env);
  if (p && p.blocked) return plainThanks();
  const did = p && await env.DB.prepare("SELECT 1 FROM identities WHERE person_id = ? AND provider = 'discord'").bind(p.id).first();
  if (!did) return redirect(`/board/signin/discord?return=${encodeURIComponent(ROLE)}${p ? "&link=1" : ""}`);
  // Taken before Discord is asked, so two accounts at once get one role
  if (!tip.person_id && await env.DB.prepare("UPDATE tips SET person_id = ? WHERE id = ? AND person_id IS NULL RETURNING id").bind(p.id, tip.id).first()) tip.person_id = p.id;
  if (tip.person_id !== p.id) return redirect(THANKS);
  const got = tip.granted_at ? "given" : await giveTreat(env, p.id);
  if (got === "given") {
    await env.DB.prepare("UPDATE tips SET granted_at = COALESCE(granted_at, ?) WHERE id = ?").bind(now(), tip.id).run();
    return card(tr("Thank you"), html`${zyperSide("fly")}<h1>${tr("You are a Treat Giver")}</h1><p class="sub">${tr("The role is beside your name on Discord now. Thank you!")}</p>`, html`<a class="btn full" href="https://zyperos.com/tip/">${tr("Back to ZyperOS")}</a>`, 200, { "set-cookie": DONE });
  }
  // Given back only when Discord says this account is not in the server, so
  // another one can take it. No answer keeps it: the role may be there already
  if (got === "absent") await env.DB.prepare("UPDATE tips SET person_id = NULL WHERE id = ? AND person_id = ? AND granted_at IS NULL").bind(tip.id, p.id).run();
  else return card(tr("Thank you"), html`${zyper()}<h1>${tr("Discord did not answer")}</h1><p class="sub">${tr("Your role is waiting for you. Try again in a moment.")}</p>`, html`<a class="btn pri full" href="${ROLE}">${tr("Try again")}</a>`);
  return card(tr("Thank you"), html`${zyper()}<h1>${tr("Join our Discord first")}</h1><p class="sub">${tr("Zyper could not find you on our Discord. Join it, then try again.")}</p>`,
    html`<a class="btn pri full" href="https://discord.gg/Ust8sE22Tm" target="_blank" rel="noopener">${tr("Join our Discord")}</a><a class="btn full" href="${ROLE}">${tr("Try again")}</a>`);
}

// --- The owner's page: nobody else sees who tipped, other maintainers included ---

export const isOwner = (p, env) => !!(p && p.roles.has("maint") && p.github && p.github.toLowerCase() === (env.REPO || "tarikbc/ZyperOS").split("/")[0].toLowerCase());
export const tipsWaiting = async env => (await env.DB.prepare("SELECT COUNT(*) AS n FROM tips WHERE state = 'asked' AND refunded_at IS NULL").first()).n;

export async function ownerPage(req, env) {
  const p = await currentPerson(req, env);
  if (!isOwner(p, env)) return notFound();
  const rows = (await env.DB.prepare("SELECT * FROM tips WHERE state != 'private' AND refunded_at IS NULL ORDER BY state != 'asked', paid_at DESC, id DESC LIMIT 100").all()).results;
  const all = await env.DB.prepare("SELECT COUNT(*) AS n, SUM(monthly) AS m FROM tips WHERE refunded_at IS NULL").first();
  const shown = rows.filter(r => r.state === "shown").length;
  const act = (r, to, word, cls = "") => html`<form method="post" action="${`/board/inbox/tips/${r.id}`}"><button class="btn small ${cls}" name="to" value="${to}">${word}</button></form>`;
  return page({ title: "Tips", person: p, crumb: "Tips", headers: PRIVATE, body: html`<h1>Tips</h1>
<p class="sub">${all.n} tips, ${all.m || 0} of them monthly. ${shown} can show${shown < SHOW_FROM ? `; the list appears on the site at ${SHOW_FROM}` : ""}. Only you see this page.</p>
<ul class="minis">${rows.map(r => html`<li class="tiprow"><span><b>${r.name}</b> · ${money(r)}${r.monthly ? " a month" : ""}${r.day_known ? ` · ${new Date(r.paid_at).toISOString().slice(0, 10)}` : ""}${r.words ? html`<br>${r.words}` : ""}</span>
${r.state === "shown" ? act(r, "hidden", "Hide") : html`${act(r, "shown", "Show it", "pri")}${r.state === "asked" ? act(r, "hidden", "Do not show") : ""}`}</li>`)}</ul>
<h2>Set up</h2><p class="small">Stripe: ${env.STRIPE_WEBHOOK_SECRET ? "its messages are checked with the secret set here." : "no secret is set yet (STRIPE_WEBHOOK_SECRET), so no tip arrives."}</p>
<p class="small">Discord: ${await treatRole(env) ? "the Treat Giver role is made, and the thank-you page offers it." : "the Treat Giver role is not made yet, so the thank-you page does not offer it."}</p>
<form method="post" action="/board/inbox/tips/role"><button class="btn small">${await treatRole(env) ? "Check the role" : "Make the role"}</button></form>
<h2>Add an older tip</h2><p class="small">Only after the person agreed to show their name and the amount.</p>
<form class="tipform" method="post" action="/board/inbox/tips"><div class="field"><label for="n">Name</label><input id="n" name="name" maxlength="${NAME_MAX}" required></div>
<div class="field"><label for="a">Amount</label><input id="a" name="amount" type="number" min="1" max="10000" step="0.01" required></div>
<div class="field"><label for="c">Currency</label><select id="c" name="currency"><option>USD</option><option>EUR</option><option>BRL</option></select></div>
<div class="field"><label for="d">Day <span class="opt">Optional</span></label><input id="d" name="day" type="date"></div>
<div class="field"><label for="w">Their words <span class="opt">Optional</span></label><input id="w" name="words" maxlength="${WORDS_MAX}"></div>
<ul class="checks tipchecks"><li><input type="checkbox" id="ok" name="agreed" value="1" required><label for="ok">They agreed</label></li></ul>
<button class="btn pri">Add</button></form>` });
}

export async function ownerAnswer(req, env, id) {
  if (!isOwner(await currentPerson(req, env), env)) return notFound();
  const to = String((await req.formData()).get("to"));
  // A private tip stays private: only one whose person asked can move
  if (["shown", "hidden"].includes(to)) await env.DB.prepare("UPDATE tips SET state = ? WHERE id = ? AND state != 'private'").bind(to, id).run();
  await listChanged(env);
  return redirect("/board/inbox/tips");
}

export async function ownerRole(req, env) {
  if (!isOwner(await currentPerson(req, env), env)) return notFound();
  await makeTreat(env);
  return redirect("/board/inbox/tips");
}

export async function ownerAdd(req, env) {
  if (!isOwner(await currentPerson(req, env), env)) return notFound();
  const f = await req.formData(), name = clean(f.get("name"), NAME_MAX), amount = Math.round(Number(f.get("amount")) * 100), cur = String(f.get("currency")).toLowerCase(), day = String(f.get("day") || "");
  if (f.get("agreed") !== "1" || !name || !(amount > 0) || !["usd", "eur", "brl"].includes(cur)) return redirect("/board/inbox/tips");
  const at = /^\d{4}-\d\d-\d\d$/.test(day) ? Date.parse(day + "T12:00:00Z") : NaN;
  await env.DB.prepare("INSERT INTO tips (amount, currency, paid_at, day_known, answered_at, name, words, state) VALUES (?, ?, ?, ?, ?, ?, ?, 'shown')")
    .bind(amount, cur, at || Date.UTC(2026, 10, 1), at ? 1 : 0, now(), name, clean(f.get("words"), WORDS_MAX) || null).run();
  await listChanged(env);
  return redirect("/board/inbox/tips");
}
