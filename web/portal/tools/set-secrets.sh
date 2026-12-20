#!/bin/sh
# Puts the Board's secrets into Cloudflare, one at a time, and makes the two
# that are only random strings by itself:
#
#   sh tools/set-secrets.sh dev     the try-out Board (wrangler.dev.toml)
#   sh tools/set-secrets.sh prod    the Board on zyperos.com
#
# Each pasted value goes straight to wrangler; nothing is written to the
# screen or to a file, except the import token, kept in
# ~/.config/zyperos/board-import-<dev|prod>.token (mode 0600) for the launch.
set -eu
cd "$(dirname "$0")/.."
case "${1:-}" in
	dev) C="-c wrangler.dev.toml" ;;
	prod) C="" ;;
	*) echo "usage: sh tools/set-secrets.sh dev|prod"; exit 2 ;;
esac
if [ "$(node -p 'process.versions.node.split(".")[0]' 2>/dev/null || echo 0)" -lt 22 ]; then
	echo "Node 22 or newer first: nvm use 24"; exit 1
fi
export WRANGLER_HIDE_BANNER=true
# shellcheck disable=SC2086
put() { npx wrangler secret put "$1" $C; }

echo "1/7 Discord: developer portal > Zyper > OAuth2 > Reset Secret. Paste it here."
put DISCORD_CLIENT_SECRET
echo "2/7 Zyper's bot token, from ~/.config/zyperos/discord-bot.token"
put DISCORD_TOKEN < "$HOME/.config/zyperos/discord-bot.token"
echo "3/7 GitHub: https://github.com/settings/applications/4123844 > Generate a new client secret. Paste it here."
put GITHUB_CLIENT_SECRET
echo "4/7 GitHub token: https://github.com/settings/personal-access-tokens/new"
echo "    Repository tarikbc/ZyperOS; Metadata and Contents, read-only. Paste it here."
put GITHUB_TOKEN
echo "5/7 Cloudflare: Turnstile > ZyperOS Board > Secret key. Paste it here."
put TURNSTILE_SECRET

hook=$(openssl rand -hex 32)
printf %s "$hook" | put GITHUB_WEBHOOK_SECRET
printf %s "$hook" | pbcopy
hook=""
echo "6/7 The webhook secret is on your clipboard: paste it in the GitHub webhook form's Secret, then press Add webhook."

mkdir -p "$HOME/.config/zyperos"
keep="$HOME/.config/zyperos/board-import-$1.token"
(umask 077; openssl rand -hex 32 > "$keep")
put IMPORT_TOKEN < "$keep"
echo "7/7 The import token is in $keep"
echo "Done."
