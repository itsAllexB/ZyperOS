// OAuth for tools: the discovery documents, and /board/mcp needs a token.
import { describe, it, expect } from "vitest";
import { env } from "cloudflare:workers";
import worker from "../src/index.js";

const get = (path, init = {}) => worker.fetch(new Request("https://zyperos.com" + path, init), { ...env, ORIGIN: "https://zyperos.com" }, { waitUntil() {}, passThroughOnException() {} });

describe("discovery", () => {
  it("the authorization server says where to sign in, get tokens and register", async () => {
    const r = await get("/.well-known/oauth-authorization-server");
    expect(r.status).toBe(200);
    const m = await r.json();
    expect(m.authorization_endpoint).toBe("https://zyperos.com/board/oauth/authorize");
    expect(m.token_endpoint).toBe("https://zyperos.com/board/oauth/token");
    expect(m.registration_endpoint).toBe("https://zyperos.com/board/oauth/register");
    expect(m.scopes_supported).toEqual(expect.arrayContaining(["board:read", "board:write", "board:approve"]));
    expect(m.code_challenge_methods_supported).toContain("S256");
  });
  it("the MCP address names itself and its server", async () => {
    const r = await get("/.well-known/oauth-protected-resource/board/mcp");
    expect(r.status).toBe(200);
    const m = await r.json();
    expect(m.resource).toBe("https://zyperos.com/board/mcp");
    expect(m.authorization_servers).toEqual(["https://zyperos.com"]);
  });
});

describe("the MCP address", () => {
  it("needs a token, and says where to get one", async () => {
    const r = await get("/board/mcp", { method: "POST", body: "{}", headers: { "content-type": "application/json" } });
    expect(r.status).toBe(401);
    expect(r.headers.get("www-authenticate")).toContain("resource_metadata=");
  });
  it("leaves the Board as it was", async () => {
    expect((await get("/board")).status).toBe(200);
  });
});

describe("registering a tool", () => {
  it("takes https and localhost addresses, and refuses others", async () => {
    const reg = uris => get("/board/oauth/register", { method: "POST", headers: { "content-type": "application/json" },
      body: JSON.stringify({ client_name: "Claude Code", redirect_uris: uris, token_endpoint_auth_method: "none", grant_types: ["authorization_code", "refresh_token"], response_types: ["code"] }) });
    expect((await reg(["http://localhost:51234/callback"])).status).toBe(201);
    expect((await reg(["http://127.0.0.1:8080/cb"])).status).toBe(201);
    expect((await reg(["https://tool.example.com/cb"])).status).toBe(201);
    expect((await reg(["http://evil.example.com/cb"])).status).toBe(400);
    expect((await reg(["myapp://cb"])).status).toBe(400);
  });
});
