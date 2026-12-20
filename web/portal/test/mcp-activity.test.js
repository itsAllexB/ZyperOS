// activity: what happened on a person's items (claimed, marked Interested,
// followed, posted) since that tool last asked, others' doings only
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, request, signedIn, person } from "./helpers.js";
import { toolToken, session, tool } from "./oauth-helpers.js";
beforeEach(wipe);
const at = (sql, ...b) => env.DB.prepare(sql).bind(...b).run();

describe("activity", () => {
  it("lists others' comments on an item you marked Interested, then nothing new", async () => {
    const [d, did] = await signedIn("tarik", { github: "tarikbc" });
    const tok = await toolToken(d); const s = await session(tok);
    const id = await request({ status: "accepted", title: "A photo viewer" });
    await call(`/board/${id}/interest`, { method: "POST", cookie: d });
    await tool(tok, s.id, "activity");
    const ana = await person("ana");
    // Written after the call that set the marker, at the real time
    await new Promise(r => setTimeout(r, 2));
    await at("INSERT INTO comments (request_id, person_id, body, created_at) VALUES (?, ?, ?, ?)", id, ana, "I can test it on my Brick.\nSecond line", Date.now());
    await at("INSERT INTO comments (request_id, person_id, body, created_at) VALUES (?, ?, ?, ?)", id, did, "My own note", Date.now());
    await new Promise(r => setTimeout(r, 2));
    const r = await tool(tok, s.id, "activity");
    expect(r.data.items).toHaveLength(1);
    expect(r.data.items[0]).toMatchObject({ id, title: "A photo viewer", why: ["interested"] });
    expect(r.data.items[0].changes).toEqual([expect.objectContaining({ kind: "comment", who: "ana", text: "I can test it on my Brick." })]);
    expect((await tool(tok, s.id, "activity")).data.items).toEqual([]);
  });
  it("covers follows, claims and own posts: steps, logs (names only) and new interest; not others' items", async () => {
    const [d, did] = await signedIn("tarik", { github: "tarikbc" });
    const tok = await toolToken(d); const s = await session(tok);
    await tool(tok, s.id, "activity");
    const followed = await request({ title: "Followed one" });
    const mine = await request({ title: "My own", person_id: did });
    const other = await request({ title: "Not mine" });
    await at("UPDATE requests SET status = 'accepted'");
    await at("INSERT INTO follows (request_id, person_id) VALUES (?, ?)", followed, did);
    const t = Date.now() + 10;
    await at("INSERT INTO events (request_id, text, person_id, created_at) VALUES (?, 'Ready to test in 1.1.3-rc.1', NULL, ?)", followed, t);
    const bo = await person("bo");
    await at("INSERT INTO media (key, request_id, person_id, type, size, slot, created_at, kind, name) VALUES ('k1', ?, ?, 'application/gzip', 10, 1, ?, 'log', 'zyperos-logs.tar.gz')", mine, bo, t);
    await at("INSERT INTO interest (request_id, person_id, created_at) VALUES (?, ?, ?)", mine, bo, t);
    await at("INSERT INTO events (request_id, text, person_id, created_at) VALUES (?, 'Accepted', NULL, ?)", other, t);
    const r = await tool(tok, s.id, "activity");
    const by = Object.fromEntries(r.data.items.map(x => [x.title, x]));
    expect(Object.keys(by).sort()).toEqual(["Followed one", "My own"]);
    expect(by["Followed one"].changes).toEqual([expect.objectContaining({ kind: "step", text: "Ready to test in 1.1.3-rc.1" })]);
    expect(by["My own"].changes.map(c => [c.kind, c.who, c.text])).toEqual(expect.arrayContaining([["logs", "bo", "Added logs"], ["interested", "bo", "Marked Interested"]]));
    expect(JSON.stringify(by["My own"])).not.toContain("zyperos-logs.tar.gz");
  });
  it("since looks back without moving where the tool stopped", async () => {
    const [d] = await signedIn("tarik", { github: "tarikbc" });
    const tok = await toolToken(d); const s = await session(tok);
    const id = await request({ status: "accepted", title: "Followed" });
    const [, did] = [d, (await env.DB.prepare("SELECT id FROM people WHERE name = 'tarik'").first()).id];
    await at("INSERT INTO follows (request_id, person_id) VALUES (?, ?)", id, did);
    await at("INSERT INTO events (request_id, text, person_id, created_at) VALUES (?, 'Accepted', NULL, ?)", id, Date.now() - 3600000);
    expect((await tool(tok, s.id, "activity")).data.items).toHaveLength(1);
    expect((await tool(tok, s.id, "activity")).data.items).toHaveLength(0);
    expect((await tool(tok, s.id, "activity", { since: new Date(Date.now() - 7200000).toISOString() })).data.items).toHaveLength(1);
    expect((await tool(tok, s.id, "activity")).data.items).toHaveLength(0);
  });
});
