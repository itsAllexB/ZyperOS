# The ZyperOS Board

Bugs and ideas for ZyperOS, at https://zyperos.com/board. Anyone reads it.
People sign in with Discord, Google or Apple (no password) to post, vote,
comment and follow; developers sign in with GitHub to claim work. Email
sign-in links and email updates are there too, but off until `SEND_EMAIL`
is "on" (Cloudflare's free plan emails only verified addresses). A new
request shows as New until a maintainer (anyone with write access to this
repository) accepts it. A PR that says `Fixes zyperos.com/board/12` (or
`Part of ...`) links to it; the merge and the release that has it move it to
Ready to test (an rc) and Released (a final), and everyone who follows it
hears so, by email or as a Discord message from Zyper.

One Cloudflare Worker (`src/index.js`) draws every page on the server, with
one D1 database (`migrations/`), pictures in R2, and email through
Cloudflare's Email Service. Its look is the site's: `public/board/board.css`
carries the tokens `make design` writes (`tools/designdef.py`), and
`tools/gen-header.mjs` copies the site's header and list of handhelds in.

## Tests

Node 22 or newer (`.nvmrc` says 24).

```sh
cd web/portal
npm install
npm test            # or, from the top: make check-board
```

## Running it on your computer

```sh
npx wrangler d1 migrations apply board-dev --local -c wrangler.dev.toml
npx wrangler dev -c wrangler.dev.toml --var ORIGIN:http://127.0.0.1:8787
```

## Setup, once (for `wrangler.dev.toml` first, then `wrangler.toml`)

1. **Database and pictures:** `npx wrangler d1 create board-dev` (and `board`),
   then put each `database_id` in its toml; `npx wrangler r2 bucket create
   board-media-dev` (and `board-media`).
2. **Email:** in Cloudflare, Email Service on the zyperos.com zone, with the
   sender `board@zyperos.com` allowed for the `EMAIL` binding.
3. **Turnstile:** a widget for `zyperos.com` (and the try-out host); its site
   key goes in `TURNSTILE_SITE_KEY`, its secret in `TURNSTILE_SECRET`.
4. **Discord sign-in:** Zyper's application, OAuth2: add the redirect
   `https://zyperos.com/board/signin/discord/callback` (and the try-out one).
   Its client secret goes in `DISCORD_CLIENT_SECRET`. `DISCORD_TOKEN` is
   Zyper's bot token, for the messages it sends.
5. **GitHub sign-in:** the GitHub OAuth app "ZyperOS Board", with two
   redirects: `https://zyperos.com/board/signin/github/callback` and the
   try-out one. Its id is in `GITHUB_CLIENT_ID`, its secret goes in
   `GITHUB_CLIENT_SECRET`.
6. **GitHub token:** a fine-grained token for this repository, read-only:
   Metadata and Contents. It asks who has write access, which release has
   a merge, and the stars and contributors the README's numbers show. It goes
   in `GITHUB_TOKEN`.
7. **Webhook:** this repository's Settings > Webhooks: payload URL
   `https://zyperos.com/board/hooks/github`, content type JSON, a secret, and
   the events Pull requests and Releases. The secret goes in
   `GITHUB_WEBHOOK_SECRET`.
8. **Import token:** a long random string in `IMPORT_TOKEN`, for
   `tools/import.mjs` at the launch.
9. **Google sign-in:** Google Cloud Console, a project, APIs & Services >
   OAuth consent screen (External, the app name and support email; scopes
   openid, email, profile, which need no review), then Credentials > Create
   OAuth client ID > Web application, with the redirects
   `https://zyperos.com/board/signin/google/callback` and the try-out one.
   Its id is `GOOGLE_CLIENT_ID` in both toml files; `sh tools/set-signins.sh
   prod` (or `dev`) puts its secret in `GOOGLE_CLIENT_SECRET`.
10. **Apple sign-in:** developer.apple.com > Certificates, Identifiers &
   Profiles: an App ID with Sign in with Apple, a Services ID (its identifier
   goes in `APPLE_SERVICES_ID`) with Sign in with Apple configured for the
   domains `zyperos.com` and the try-out host and the return URLs
   `https://zyperos.com/board/signin/apple/callback` and the try-out one, and
   a key with Sign in with Apple (its Key ID in `APPLE_KEY_ID`, the
   downloaded .p8 file in `APPLE_PRIVATE_KEY`); the Team ID goes in
   `APPLE_TEAM_ID`. The ids are in both toml files; the same script puts the
   key file in `APPLE_PRIVATE_KEY`. The Board signs its own
   short client secret with the key for each sign-in, so nothing needs
   renewing every 6 months.

`sh tools/set-secrets.sh dev` (or `prod`) asks for each one in turn, makes the webhook secret and the import token by itself, and puts the webhook secret on the clipboard for GitHub's form. By hand, each secret, typed at the prompt (add `-c wrangler.dev.toml` for the try-out):

```sh
npx wrangler secret put DISCORD_CLIENT_SECRET
npx wrangler secret put DISCORD_TOKEN
npx wrangler secret put GITHUB_CLIENT_SECRET
npx wrangler secret put GITHUB_TOKEN
npx wrangler secret put GITHUB_WEBHOOK_SECRET
npx wrangler secret put TURNSTILE_SECRET
npx wrangler secret put IMPORT_TOKEN
```

## Deploy

```sh
npx wrangler d1 migrations apply board --remote
npx wrangler deploy
```

`wrangler.toml` routes `zyperos.com/board*` to the Worker, in front of the
site on Cloudflare Pages. Check that the Worker answers there:
`curl -sI https://zyperos.com/board | grep x-board` shows `x-board: 1`.

The try-out Board: `npx wrangler deploy -c wrangler.dev.toml`, on workers.dev
with its own database; set its `ORIGIN` to the address wrangler prints.

## The README's live pictures

The project's README shows two pictures the Board draws (`src/readme.js`),
in the launcher's light theme (Beard) and, with `-dark`, its dark one (Salt
& Pepper):

- `/board/readme.png` and `/board/readme-dark.png` (1280 x 700): the five
  open ideas with the most votes, then up to four items in progress or ready
  to test (the newest step first) and, while there is room, the latest
  released ones.
- `/board/readme-community.png` and `/board/readme-community-dark.png`
  (1280 x 230): card images written (the Downloads badge's
  `downloads.json`), people on Discord, GitHub stars and contributors.

The timer asks `downloads.json`, Discord (`DISCORD_TOKEN`,
`DISCORD_GUILD_ID`) and GitHub (`GITHUB_TOKEN`) for the numbers once an hour
and keeps them in the `settings` table (`community`). A picture is drawn
only from what is kept, so it never waits for them; a number not known yet,
such as Discord's on the try-out, is a dash. Each PNG is kept in R2
(`readme/*.png`) until what it shows changes, and goes out with
`Cache-Control: public, max-age=3600`, so GitHub's image proxy asks again
about once an hour. In the README:

```html
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="https://zyperos.com/board/readme-dark.png">
  <img src="https://zyperos.com/board/readme.png" width="640" alt="On the ZyperOS Board now: the most wanted ideas, and what is on its way">
</picture>
```

## The launch import

Requests moved here from Discord and GitHub go in as drafts only maintainers
see (New > Drafts to publish). A GitHub author is kept by the account's
number, never the login.

```sh
IMPORT_TOKEN=... node tools/import.mjs drafts.json --to https://zyperos.com
```

`drafts.json` is an array of `{kind, title, body, handheld, area,
origin_provider, origin_id, origin_name, origin_url}`. When an author signs in
with that Discord or GitHub account, their requests become theirs.

## Connecting a coding tool (MCP)

The Board is an MCP server at `https://zyperos.com/board/mcp`. A tool signs
in with OAuth in the browser: you sign in to the Board (GitHub or Discord)
and allow it on a consent page. With Claude Code:

```bash
claude mcp add --transport http zyper-board https://zyperos.com/board/mcp
```

Then run `/mcp` in Claude Code and choose the server to sign in.

- **Read the Board** (always): search, one item (with its comments,
  Helpful votes, and links to its pictures and videos), your work, a
  version's plan, an rc's tests, and (maintainers) what waits for review and
  what became of your drafts (waiting, ran with its link, or dropped).
- **Change things** (always): claim, comment, post, Works / Still broken,
  and (maintainers) plan a version, area, Needs design, Done means. A
  maintainer's public changes (comments, posts, accept, close, merge,
  questions to reporters) become drafts that wait for that maintainer at
  `/board/inbox/sessions`.
- **Approve your drafts** (only if you tick it on the consent page): the
  tool opens the draft's page on the Board, which shows every word, and you
  press Approve there in your signed-in browser. A tool can never approve by
  itself: its token cannot act as your browser.

Your Board page lists each connected tool, with Cancel. A block or a deleted
account cancels every tool of that person. Limits: 60 calls a minute and
30 changes an hour per tool, plus the website's own daily limits.

Setup: the `OAUTH_KV` KV namespace (tokens and grants, hashed by the
library), and a second route for the OAuth discovery documents at the site
root: `zyperos.com/.well-known/oauth*`.
