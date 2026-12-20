// The review inbox: a maintainer fixes a post before it goes live
// (the Discord notice of what waits for review is in review-wait.test.js)
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request, person } from "./helpers.js";

beforeEach(wipe);

describe("editing a post under review", () => {
  it("the card has Edit, and saving comes back to the review", async () => {
    const [c] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const id = await request({ status: "new", title: "Vulken Support" });
    const inbox = await (await call("/board/inbox", { cookie: c })).text();
    expect(inbox).toContain(`href="/board/${id}/edit?from=inbox"`);
    const form = await (await call(`/board/${id}/edit?from=inbox`, { cookie: c })).text();
    expect(form).toContain('name="from" value="inbox"');
    expect(form).toContain('href="/board/inbox"');
    const r = await call(`/board/${id}/edit`, { method: "POST", cookie: c, form: { title: "Vulkan support", body: "Vulkan for ports and cores", kind: "idea", handheld: "Every handheld", from: "inbox" } });
    expect(r.headers.get("location")).toBe("/board/inbox");
    expect((await env.DB.prepare("SELECT title, status FROM requests WHERE id = ?").bind(id).first())).toEqual({ title: "Vulkan support", status: "new" });
  });
});
