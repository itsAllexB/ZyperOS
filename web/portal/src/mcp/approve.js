// Approving a draft. A maintainer may let a tool approve by itself ("Approve
// without the browser", the board:approve_now scope): approve then runs the
// draft at once and keeps that it came through the MCP. Otherwise the token
// can never approve by itself: the tool opens
// the draft's page on the Board (MCP elicitation in URL mode), and only the
// person's signed-in browser presses Approve there (a website session, which
// a token cannot give). The tool waits on an open stream and hears when the
// draft ran; a tool without links gets the link to open.
import { now } from "../db.js";
import { runDraft } from "./drafts.js";

const WAIT_MS = 300000, POLL_MS = 500;

// The tool's answer to the link (decline or cancel ends the wait early),
// from the same session, person and tool that was asked
export async function answerElicit(env, sid, personId, msg, clientId = "") {
  if (!sid || typeof msg.id !== "string") return;
  const answer = msg.result && typeof msg.result === "object" ? { action: String(msg.result.action || "") } : { action: "error" };
  await env.DB.prepare("UPDATE mcp_elicits SET answer = ? WHERE id = ? AND session_id = ? AND person_id = ? AND answer IS NULL AND session_id IN (SELECT id FROM mcp_sessions WHERE client_id = ?)")
    .bind(JSON.stringify(answer), msg.id, sid, personId, String(clientId)).run();
}

const sse = obj => `event: message\ndata: ${JSON.stringify(obj)}\n\n`;
const sleep = ms => new Promise(r => setTimeout(r, ms));

export const approveTool = {
  name: "approve", title: "Approve a draft", scope: "approve",
  description: "Approve one of your waiting drafts. With Approve without the browser on (maintainers), it runs the draft at once; otherwise it opens the draft on the Board, where you approve it in your signed-in browser, waits up to 5 minutes and says whether it ran.",
  input: { type: "object", properties: { draft: { type: "integer", minimum: 1 } }, required: ["draft"], additionalProperties: false },
  async run({ env, ctx, person, session, scope = [], args, rpcId }) {
    const id = Number(args.draft);
    const d = Number.isInteger(id) && await env.DB.prepare("SELECT id FROM mcp_drafts WHERE id = ? AND person_id = ? AND status = 'waiting'").bind(id, person.id).first();
    if (!d) return { error: "No such waiting draft of yours." };
    if (scope.includes("board:approve_now") && person.roles.has("maint")) {
      const r = await runDraft(env, ctx, person, d.id, {}, null, "mcp");
      return r.ok ? { done: true, text: `Done: ${r.url || "it ran"}`, url: r.url || null } : { error: `${r.error} The draft still waits.` };
    }
    const open = `${env.ORIGIN}/board/inbox/sessions/${d.id}/approve`;
    if (!session || session.elicitation < 2) return { open, next: "Open this link in your browser to approve it. Only your signed-in browser can approve." };
    const ask = crypto.randomUUID();
    await env.DB.prepare("INSERT INTO mcp_elicits (id, session_id, person_id, draft_id, created_at) VALUES (?, ?, ?, ?, ?)").bind(ask, session.id, person.id, d.id, now()).run();
    const { readable, writable } = new TransformStream();
    const w = writable.getWriter(), enc = new TextEncoder();
    const send = o => w.write(enc.encode(sse(o)));
    const wait = Math.min(WAIT_MS, Number(env.MCP_WAIT_MS) || WAIT_MS);
    (async () => {
      try {
        await send({ jsonrpc: "2.0", id: ask, method: "elicitation/create", params: { mode: "url", elicitationId: ask, url: open,
          message: "Open the ZyperOS Board to read this change and approve it in your browser." } });
        let text = "Not approved in time: it still waits for your OK.";
        for (const end = Date.now() + wait; Date.now() < end;) {
          await sleep(POLL_MS);
          const r = await env.DB.prepare("SELECT status, result FROM mcp_drafts WHERE id = ?").bind(d.id).first();
          if (r && r.status === "done" && r.result !== "running") { text = `Done: ${r.result || "it ran"}`; break; }
          if (r && r.status === "dropped") { text = "Dropped on the Board."; break; }
          const e = await env.DB.prepare("SELECT answer FROM mcp_elicits WHERE id = ?").bind(ask).first();
          if (e && e.answer && JSON.parse(e.answer).action !== "accept") { text = "Declined: it still waits for your OK."; break; }
        }
        // "Complete" only when the page was used: approved (ran) or dropped
        if (text.startsWith("Done") || text.startsWith("Dropped")) await send({ jsonrpc: "2.0", method: "notifications/elicitation/complete", params: { elicitationId: ask } });
        await send({ jsonrpc: "2.0", id: rpcId, result: { content: [{ type: "text", text }] } });
      } catch {
        try { await send({ jsonrpc: "2.0", id: rpcId, result: { isError: true, content: [{ type: "text", text: "That did not work. The draft still waits." }] } }); } catch {}
      } finally {
        await env.DB.prepare("DELETE FROM mcp_elicits WHERE id = ?").bind(ask).run().catch(() => {});
        try { await w.close(); } catch {}
      }
    })();
    return new Response(readable, { headers: { "content-type": "text/event-stream", "cache-control": "no-store" } });
  },
};
