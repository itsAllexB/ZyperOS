// The sign-in pages: one card, the services' own marks, Discord first,
// GitHub for developers, email last, the human check only when needed
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { wipe, call, mailbox } from "./helpers.js";

beforeEach(async () => {
  await wipe();
  vi.spyOn(globalThis, "fetch").mockImplementation(async url => {
    if (String(url).includes("challenges.cloudflare.com/turnstile")) return Response.json({ success: true });
    throw new Error("unexpected fetch " + url);
  });
});
afterEach(() => vi.restoreAllMocks());
const text = async r => (await r).text();

describe("the sign-in page", () => {
  it("is one card with Discord's and GitHub's marks, then email", async () => {
    const t = await text(call("/board/signin?return=%2Fboard%2Fnew%3Fkind%3Dbug"));
    expect(t).toContain('class="gate"');
    expect(t).toMatch(/<a class="sso discord"[^>]*><svg[^>]*aria-hidden="true"/);
    expect(t).toMatch(/<a class="sso github"[^>]*><svg[^>]*aria-hidden="true"/);
    expect(t.indexOf("sso github")).toBeLessThan(t.indexOf('action="/board/signin/email"'));
    expect(t).toContain("or with your email");
    // The human check waits for Send, and shows in a popup only if Cloudflare needs a click
    expect(t).not.toContain('class="cf-turnstile"');
    expect(t).toMatch(/<form[^>]*data-human="[^"]+"/);
    expect(t).toContain('<input type="hidden" name="cf-turnstile-response" value="">');
    expect(t).toMatch(/<dialog class="human"[^>]*>[\s\S]*class="human-box"/);
    expect(t).toContain("turnstile/v0/api.js?render=explicit");
    expect(t).toContain('href="/board/privacy"');
    expect(t).toContain("No password");
  });
  it("keeps the reason the person came for", async () => {
    expect(await text(call("/board/signin?return=%2Fboard%2Fnew%3Fkind%3Dbug"))).toContain("Sign in to send your bug");
  });
});

describe("after the email is sent", () => {
  it("shows the same card, the address, the code field and a way back", async () => {
    const box = mailbox();
    const t = await text(call("/board/signin/email", { method: "POST", form: { email: "dario@example.com", "cf-turnstile-response": "tok", return: "/board/new" }, envOver: { EMAIL: box } }));
    expect(t).toContain('class="gate"');
    expect(t).toContain("dario@example.com");
    expect(t).toContain('name="code"');
    expect(t).toContain("Use another email");
  });
});
