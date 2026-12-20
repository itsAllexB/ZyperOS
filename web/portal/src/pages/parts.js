// Pieces several pages share: a request's status chip and its board row.
import { html, raw } from "../http.js";
import { px } from "./pixel.js";

export const STATUS = { new: "New", accepted: "Accepted", progress: "In progress", ready: "Ready to test", released: "Released", closed: "Closed", merged: "Merged", hidden: "Hidden", draft: "Draft" };
export const KIND = { bug: "Bug", idea: "Idea" };

export function chip(r) {
  if (r.status === "ready") return html`<span class="chip ready">Ready to test · ${r.ready_in}</span>`;
  if (r.status === "released") return html`<span class="chip released">Released${r.released_in ? html` · ${r.released_in}` : ""}</span>`;
  if (r.status === "progress" && r.merged) return html`<span class="chip progress">Merged · in the next build</span>`;
  if (r.status === "merged" && r.merged_into) return html`<span class="chip merged">Joined #${r.merged_into}</span>`;
  return html`<span class="chip ${r.status}">${STATUS[r.status]}</span>${r.needs_design ? html` <span class="chip design">Needs design</span>` : ""}${r.asked ? html` <span class="chip asked">Waiting for an answer</span>` : ""}`;
}

const UP = px("up");
export function voteButton(r, { from = "" } = {}) {
  return html`<form method="post" action="${`/board/${r.id}/vote`}" class="voteform">${from ? html`<input type="hidden" name="return" value="${from}">` : ""}
<button class="vote${r.voted ? " on" : ""}" type="submit" aria-pressed="${r.voted ? "true" : "false"}" aria-label="${r.voted ? "Remove your vote" : "Vote"}">${UP}<span>${r.votes}</span></button></form>`;
}

// Interested on the list: a ribbon hanging from the card's top edge with
// the number of developers interested. A developer's is a button: faint with
// "+" while nobody is, grey with the number, lime once it is in their picks.
// Everyone else sees the grey ribbon only where someone is interested.
const OPEN = ["accepted", "progress", "ready"];
export function ribbon(r, dev) {
  if (!OPEN.includes(r.status)) return "";
  const n = r.looking || 0;
  if (dev) return html`<form method="post" action="${`/board/${r.id}/interest`}" class="ribform"><input type="hidden" name="return" value="board">
<button class="${r.mine_look ? "ribbon on" : n ? "ribbon" : "ribbon zero"}" type="submit" aria-pressed="${r.mine_look ? "true" : "false"}" aria-label="${r.mine_look ? "Not interested anymore" : "I'm interested"}" title="${r.mine_look ? "In your Picked. Press to remove." : "Save to Picked: show others you are interested"}"><span>${n || "+"}</span></button></form>`;
  return n ? html`<span class="ribbon still" title="${`${n} ${n === 1 ? "developer is" : "developers are"} interested`}"><span>${n}</span></span>` : "";
}
// The list's status tags lead the info line; the plain Accepted, every open
// item's state, is left out
export function rowTags(r) {
  const t = String(chip(r)).replace(/<span class="chip accepted">Accepted<\/span>\s?/, "").trim();
  return t ? html`<span class="tags">${raw(t)}</span>` : "";
}

// A phone's short info line (board.css shows it under 520 px, in place of
// the full one): the status tags, the handheld when it is one, the
// comments' count with a speech bubble
const TALK = px("talk");
function phoneMeta(r) {
  return html`<span class="pmeta">${rowTags(r)}${r.handheld && r.handheld !== "Every handheld" ? html`<span class="hh">${r.handheld}</span>` : ""}${r.comments ? html`<span class="cm" aria-label="${r.comments === 1 ? "1 comment" : `${r.comments} comments`}">${TALK}${r.comments}</span>` : ""}</span>`;
}

export function row(r, { dev = false } = {}) {
  const rib = ribbon(r, dev);
  return html`<li class="${rib ? "row rib" : "row"}">${voteButton(r, { from: "board" })}
<a class="rt" href="${`/board/${r.id}`}"><span class="ti"><span class="kd">${px(r.kind)}</span>${r.title}</span>
<span class="meta">${rowTags(r)}${px(r.kind)}${KIND[r.kind]} · ${r.handheld || "Every handheld"}${r.author ? html` · by ${r.author}` : ""}${r.planned_for && ["new", "accepted", "progress", "ready"].includes(r.status) ? html` · for ${r.planned_for}` : ""}${r.comments ? html` · ${r.comments === 1 ? "1 comment" : `${r.comments} comments`}` : ""}</span>${phoneMeta(r)}</a>${rib}</li>`;
}
