// For developers: how to reach the Board from a coding tool (src/mcp/), in
// words a contributor reads once. The tool lists follow src/mcp/tools.js and
// src/mcp/writes.js, and the limits src/mcp/server.js.
import { html } from "../http.js";
import { page } from "./layout.js";

const ADD = "claude mcp add --transport http zyper-board https://zyperos.com/board/mcp";

export function developersPage(env) {
  const url = `${env.ORIGIN || "https://zyperos.com"}/board/mcp`;
  const line = (text) => html`<p class="prline"><code>${text}</code><button type="button" class="btn quiet" data-copy="${text}">Copy</button></p>`;
  return page({ title: "For developers", crumb: "For developers", description: "Use the ZyperOS Board from your coding tool: read bugs and ideas with their comments, claim one, and post what you find.", body: html`<div class="devhead"><div><h1>For developers</h1>
<p class="sub">Working on ZyperOS? Your coding tool can use the Board while you work: read a bug with its comments, pictures and videos, claim it, and tell people how it goes. The Board is an MCP server, so any tool that speaks MCP can connect.</p></div><img class="devart" src="/board/dev-art.svg" width="244" height="116" alt=""></div>
<h2>Connect</h2>
<p>With Claude Code, add the Board once:</p>
${line(ADD)}
<p>Then run <code>/mcp</code>, pick the Board and sign in. Other tools take the server's address:</p>
${line(url)}
<p>Your tool opens the Board in your browser. You sign in as you always do and allow the tool there.</p>
<h2>What your tool can do</h2>
<ul class="list">
<li><strong>Read:</strong> search bugs and ideas, open one with its comments, pictures and videos, see what you work on, what a version plans, and an rc's tests.</li>
<li><strong>Work:</strong> claim an item, join a claim, let it go, comment, post a bug or an idea, and report Works for me or Still broken.</li>
</ul>
<p>What your tool does, it does as you, the same as on this website, and under the same rules.</p>
<h2>You stay in charge</h2>
<ul class="list">
<li><a href="/board/me">Your page</a> lists every tool you connected, with Cancel.</li>
<li>A tool makes up to 60 calls a minute and 30 changes an hour.</li>
<li>Maintainers' public changes wait as drafts. The Board shows every word, and only a maintainer in their signed-in browser can approve one.</li>
</ul>` });
}
