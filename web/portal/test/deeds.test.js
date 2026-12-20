// Small deeds: testing a fix, logs that helped, a crash found.
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, request, signedIn, person } from "./helpers.js";

let m;
beforeEach(async () => { await wipe(); [m] = await signedIn("tarik", { github: "tarikbc", maint: true }); });
const bones = pid => env.DB.prepare("SELECT kind, amount, status FROM bones WHERE person_id = ? ORDER BY id").bind(pid).all().then(r => r.results);

describe("Works and Still broken", () => {
  it("earn 5 that wait for the release", async () => {
    const [c, p] = await signedIn("tester");
    const id = await request({ status: "ready" });
    await env.DB.prepare("UPDATE requests SET ready_in = '1.1.3-rc.1' WHERE id = ?").bind(id).run();
    await env.DB.prepare("INSERT INTO follows (request_id, person_id) VALUES (?, ?)").bind(id, p).run();
    await call(`/board/${id}/works`, { method: "POST", cookie: c });
    expect(await bones(p)).toEqual([{ kind: "verify", amount: 5, status: "held" }]);
  });
  it("pay nothing to someone who does not follow it, or on a request already released", async () => {
    const [c, p] = await signedIn("drive-by");
    const ready = await request({ status: "ready" });
    await call(`/board/${ready}/works`, { method: "POST", cookie: c });
    const out = await request({ status: "released" });
    await env.DB.prepare("INSERT INTO follows (request_id, person_id) VALUES (?, ?)").bind(out, p).run();
    await call(`/board/${out}/works`, { method: "POST", cookie: c });
    expect(await bones(p)).toEqual([]);
  });
});

describe("logs that helped", () => {
  it("a maintainer marks them, and their sender earns 10", async () => {
    const p = await person("sender");
    const id = await request({ status: "progress", kind: "bug" });
    await env.DB.prepare("INSERT INTO media (key, request_id, person_id, type, size, slot, created_at, kind, name) VALUES ('l/1/a.tar.gz', ?, ?, 'application/gzip', 10, 900, 1, 'log', 'a.tar.gz')").bind(id, p).run();
    const page = await (await call(`/board/${id}`, { cookie: m })).text();
    expect(page).toContain(`action="/board/${id}/logs/helped"`);
    await call(`/board/${id}/logs/helped`, { method: "POST", cookie: m, form: { key: "l/1/a.tar.gz" } });
    expect(await bones(p)).toEqual([{ kind: "logs_helped", amount: 10, status: "ok" }]);
  });
  it("is for maintainers only", async () => {
    const [c] = await signedIn("other");
    const id = await request({ status: "progress", kind: "bug" });
    expect((await call(`/board/${id}/logs/helped`, { method: "POST", cookie: c, form: { key: "x" } })).status).toBe(404);
  });
});

describe("a crash found", () => {
  it("a maintainer's mark gives the reporter the secret Squeaky Duck", async () => {
    const p = await person("finder");
    const id = await request({ status: "accepted", kind: "bug", person_id: p });
    await call(`/board/${id}/crash`, { method: "POST", cookie: m });
    expect((await env.DB.prepare("SELECT crash FROM requests WHERE id = ?").bind(id).first()).crash).toBe(1);
    expect((await env.DB.prepare("SELECT toy FROM toys WHERE person_id = ?").bind(p).first()).toy).toBe("duck");
  });
});
