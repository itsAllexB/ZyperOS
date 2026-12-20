import { describe, it, expect } from "vitest";
import { html, raw, sameOrigin } from "../src/http.js";

describe("html", () => {
  it("escapes what it is given", () => {
    const x = `<script>alert("a" & 'b')</script>`;
    expect(String(html`<p>${x}</p>`)).toBe("<p>&lt;script&gt;alert(&quot;a&quot; &amp; &#39;b&#39;)&lt;/script&gt;</p>");
  });
  it("passes raw() and nested html through", () => {
    expect(String(html`<div>${raw("<b>x</b>")}${html`<i>${"<"}</i>`}</div>`)).toBe("<div><b>x</b><i>&lt;</i></div>");
  });
  it("joins arrays", () => {
    expect(String(html`<ul>${["a", "<"].map(v => html`<li>${v}</li>`)}</ul>`)).toBe("<ul><li>a</li><li>&lt;</li></ul>");
  });
  it("prints nothing for null, undefined and false", () => {
    expect(String(html`${null}${undefined}${false}`)).toBe("");
  });
});

describe("sameOrigin", () => {
  const env = { ORIGIN: "https://zyperos.com" };
  const post = o => new Request("https://zyperos.com/board/new", { method: "POST", headers: o ? { Origin: o } : {} });
  it("takes the board's own origin", () => expect(sameOrigin(post("https://zyperos.com"), env)).toBe(true));
  it("refuses another origin", () => expect(sameOrigin(post("https://evil.example"), env)).toBe(false));
  it("refuses a POST with no Origin", () => expect(sameOrigin(post(null), env)).toBe(false));
  it("takes a GET with no Origin", () => expect(sameOrigin(new Request("https://zyperos.com/board"), env)).toBe(true));
});
