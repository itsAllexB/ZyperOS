// The frame of every Board page: the site's header, the Board's style sheet.
import { html, raw, htmlResponse } from "../http.js";
import { HEADER_HTML, HEADER_CSS } from "../gen/header.js";
import { zyper } from "./zyper.js";
import { ASSET_V } from "../gen/assets.js";
import { context } from "../ctx.js";
import { px } from "./pixel.js";

// The Board's own header under the site's: Zyper and Board, where you are,
// then To review (maintainers), Updates and you, or Sign in; Zyper at the
// right end, as at the right of the menus' heading (DESIGN.md 10): he hops
// when something works.
function bar(person, crumb) {
  const { waiting = 0, path = "/board" } = context();
  const back = encodeURIComponent(/^\/board\/signin/.test(path) ? "/board" : path);
  return html`<nav class="bbar" aria-label="Board"><a href="/board" class="home">Board</a>${crumb ? html`<span class="crumb" aria-hidden="true">/</span><span class="here">${crumb}</span>` : ""}<span class="sp"></span>
${person && person.roles && person.roles.has("mod") ? html`<a class="pill" href="/board/inbox">To review${waiting ? html` <b>${waiting}</b>` : ""}</a>` : ""}
${person ? html`<a href="/board/updates" class="bell" aria-label="${person.unread ? `Updates, ${person.unread} new` : "Updates"}">${px("bell")}${person.unread ? html`<b class="count-dot">${person.unread}</b>` : ""}</a>
<a class="me" href="/board/me"><i class="av" aria-hidden="true">${[...person.name][0].toUpperCase()}</i><span>${person.name}</span></a>`
  : html`<a class="btn small" href="${"/board/signin?return=" + back}">Sign in</a>`}
<span class="corner">${zyper("", "tiny")}</span></nav>`;
}

const DESC = "Bugs and ideas for ZyperOS. Post, vote, and follow each one to its release.";

export function page({ title, body, status = 200, headers = {}, person, description = DESC, crumb = "", image = "", imageAlt = "" }) {
  if (person === undefined) person = context().person || null;
  const desc = String(description || DESC).replace(/\s+/g, " ").slice(0, 200);
  return htmlResponse(html`<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>${title} · ZyperOS</title>
<meta name="color-scheme" content="light dark">
<meta name="description" content="${desc}">
<meta property="og:type" content="website">
<meta property="og:site_name" content="ZyperOS">
<meta property="og:title" content="${title} · ZyperOS">
<meta property="og:description" content="${desc}">
<meta property="og:image" content="${image || "https://zyperos.com/board/og.png?v=" + ASSET_V.og}">
<meta property="og:image:width" content="1200">
<meta property="og:image:height" content="630">
<meta property="og:image:alt" content="${imageAlt || "The ZyperOS Board: bugs and ideas, with votes and where each one stands"}">
<meta name="twitter:card" content="summary_large_image">
<meta name="twitter:image" content="${image || "https://zyperos.com/board/og.png?v=" + ASSET_V.og}">
<link rel="icon" href="https://zyperos.com/favicon.svg" type="image/svg+xml">
<link rel="preconnect" href="https://fonts.googleapis.com">
<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=Lexend:wght@400;600&amp;display=swap">
<style>${raw(HEADER_CSS)}</style>
<link rel="stylesheet" href="${"/board/board.css?v=" + ASSET_V.css}">
</head>
<body>
${raw(HEADER_HTML)}
<div class="wrap0">${bar(person, crumb)}</div>
<main class="wrap">${body}</main>
<footer class="wrap foot"><a href="/board/developers">For developers</a> · <a href="/board/privacy">Privacy</a> · <a href="https://github.com/tarikbc/ZyperOS">Code</a></footer>
<script src="/board/site-header.js" defer></script>
<script src="${"/board/board.js?v=" + ASSET_V.js}" defer></script>
</body>
</html>`, status, headers);
}

export const notFound = () => page({ title: "Not found", status: 404, body: html`<div class="lone">${zyper("tilt")}<h1>Not found</h1><p class="sub">There is nothing here. <a href="/board">Back to the board</a>.</p></div>` });
