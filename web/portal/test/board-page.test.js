import { describe, it, expect } from "vitest";
import { SELF } from "cloudflare:test";

describe("the board page", () => {
  it("is HTML in the site's look", async () => {
    const r = await SELF.fetch("https://zyperos.com/board");
    expect(r.status).toBe(200);
    expect(r.headers.get("content-type")).toMatch(/^text\/html/);
    expect(r.headers.get("x-board")).toBe("1");
    const t = await r.text();
    expect(t).toContain("zy-site-header");
    expect(t).toContain("<title>Bugs and ideas · ZyperOS</title>");
    expect(t).toMatch(/<a [^>]*href="\/board\/new"[^>]*>Post a bug or idea<\/a>/);
    expect(t).toMatch(/<link rel="stylesheet" href="\/board\/board\.css\?v=[0-9a-f]{10}">/);
  });
  it("answers an unknown path with a 404 in the same layout", async () => {
    const r = await SELF.fetch("https://zyperos.com/board/nope");
    expect(r.status).toBe(404);
    const t = await r.text();
    expect(t).toContain("zy-site-header");
    expect(t).toContain("Not found");
  });
  it("serves its style sheet", async () => {
    const r = await SELF.fetch("https://zyperos.com/board/board.css");
    expect(r.status).toBe(200);
    expect(await r.text()).toContain("generated:tokens");
  });
});
