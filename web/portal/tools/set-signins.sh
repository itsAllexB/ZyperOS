#!/bin/sh
# Puts the Google and Apple sign-in keys into Cloudflare:
#
#   sh tools/set-signins.sh dev     the try-out Board (wrangler.dev.toml)
#   sh tools/set-signins.sh prod    the Board on zyperos.com
#
# The public ids are in the toml files; this asks only for the two secrets.
# Each "Continue with ..." button shows once its secret is there. Pasted
# values go straight to wrangler; nothing is written to the screen or a file.
set -eu
cd "$(dirname "$0")/.."
case "${1:-}" in
	dev) C="-c wrangler.dev.toml" ;;
	prod) C="" ;;
	*) echo "usage: sh tools/set-signins.sh dev|prod [path/to/AuthKey_94HFA35T62.p8]"; exit 2 ;;
esac
if [ "$(node -p 'process.versions.node.split(".")[0]' 2>/dev/null || echo 0)" -lt 22 ]; then
	echo "Node 22 or newer first: nvm use 24"; exit 1
fi
export WRANGLER_HIDE_BANNER=true
# shellcheck disable=SC2086
put() { npx wrangler secret put "$1" $C; }

# Read here (hidden) and checked, so an empty paste never becomes the secret
printf "1/2 Google: the ZyperOS Board client's secret (Google Cloud > Google Auth Platform > Clients > ZyperOS Board).\n    Paste it and press Return (it does not show): "
stty -echo 2>/dev/null || true; read -r GSECRET; stty echo 2>/dev/null || true; echo
if [ "${#GSECRET}" -lt 20 ]; then echo "    That paste was empty or too short (${#GSECRET} characters). Copy the secret again, then run this again."; exit 1; fi
printf %s "$GSECRET" | put GOOGLE_CLIENT_SECRET
unset GSECRET
KEY="${2:-$HOME/Downloads/AuthKey_94HFA35T62.p8}"
case "$KEY" in "~/"*) KEY="$HOME/${KEY#"~/"}" ;; esac
[ -f "$KEY" ] || { echo "No Apple key file at $KEY (give its path as the second word)"; exit 1; }
echo "2/2 Apple: the Sign in with Apple key from $KEY"
put APPLE_PRIVATE_KEY < "$KEY"
echo "Done. The Google and Apple buttons show on the sign-in page now."
