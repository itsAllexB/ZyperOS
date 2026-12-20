#!/bin/sh
# Draw each handheld page's social card, web/site/og/<slug>.png (1200 x 630),
# from tools/site-og-handheld.html: the handheld's name (the page's name:, or
# web/site/devices.json's for its device:), the page's card: line
# (web/site/handhelds/<slug>.html) and the handheld's poster (web/site/models/): the
# R36S's for a handheld with no model of its own, or the screenshot a shot:
# key names (res/readme/). mk/blog.py points the page's og:image, and its
# guides' on the blog, at the card.
#
#   sh tools/site-og-handhelds.sh
#
# Needs Google Chrome (CHROME= names another) and ImageMagick's magick. Run it
# again after a page's card line or a poster changes, and commit what it
# writes: Cloudflare Pages' build has neither tool.
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
CHROME=${CHROME:-"/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"}
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
mkdir -p "$ROOT/web/site/og"
python3 - "$ROOT" >"$TMP/cards" <<'PY'
import json, sys, urllib.parse
from pathlib import Path
root = Path(sys.argv[1])
devices = {d["id"]: d for d in json.loads((root / "web/site/devices.json").read_text())["devices"]}
for src in sorted((root / "web/site/handhelds").glob("*.html")):
    keys = dict(l.split(":", 1) for l in src.read_text().partition("\n---\n")[0].splitlines() if ":" in l)
    keys = {k.strip(): v.strip() for k, v in keys.items()}
    d = devices.get(keys.get("device", ""))
    words = {"name": keys.get("name") or d["name"], "line": keys["card"], "path": "/handhelds/%s/" % src.stem}
    if keys.get("shot"):
        words["shot"] = keys["shot"]
    else:
        # A handheld with no model of its own wears the R36S's poster (mk/blog.py's PLACEHOLDER)
        words["poster"] = (d or devices["r36s"])["model"]["poster"]
    print(src.stem, urllib.parse.urlencode(words))
PY
while read -r id query; do
	"$CHROME" --headless=new --disable-gpu --hide-scrollbars \
		--allow-file-access-from-files --force-device-scale-factor=1 \
		--virtual-time-budget=8000 --user-data-dir="$TMP/profile" \
		--window-size=1200,630 --screenshot="$TMP/$id.png" \
		"file://$ROOT/tools/site-og-handheld.html?$query" >/dev/null 2>&1
	[ -s "$TMP/$id.png" ] || { echo "site-og-handhelds: Chrome drew nothing for $id" >&2; exit 1; }
	magick "$TMP/$id.png" -strip "$ROOT/web/site/og/$id.png"
	echo "site-og-handhelds: web/site/og/$id.png"
done <"$TMP/cards"
