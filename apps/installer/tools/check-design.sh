#!/bin/sh
# Whether the installer's page still wears ZyperOS's design, as the rest of
# this repository has it: ui/style.css's color block against the one
# tools/designdef.py writes into res/web/app.css (make design), and the
# fonts and Zyper marks in ui/ against res/, and the 3D handhelds in ui/3d
# against web/site/ (tools/site-3d.py). They are copies because the page is
# built from ui/ alone (Tauri's frontendDist), on every system; the Android
# app's are copies because Android takes its resources from its own tree.
set -eu
cd "$(dirname "$0")/.."
RES=../../res
fail=0
block() { sed -n '/\/\* generated:tokens \*\//,/\/\* \/generated:tokens \*\//p' "$1"; }
A=$(mktemp)
B=$(mktemp)
trap 'rm -f "$A" "$B"' EXIT
block "$RES/web/app.css" > "$A"
block ui/style.css > "$B"
if [ ! -s "$A" ]; then
	echo "check-design: $RES/web/app.css has no generated token block" >&2
	fail=1
elif ! cmp -s "$A" "$B"; then
	echo "check-design: ui/style.css's colors differ from $RES/web/app.css:" >&2
	diff "$A" "$B" >&2 || true
	echo "check-design: copy the block between /* generated:tokens */ and /* /generated:tokens */ over" >&2
	fail=1
fi
# The Android app's too (../android/app/src/main), its font, its lockup
# for each theme (the README's: the light one on Beard, the other on Salt &
# Pepper) and Zyper on its finished screen, as the page's; its colors are
# written by tools/designdef.py, which check-design holds
APP=../android/app/src/main
for pair in "fonts/menu.ttf ui/fonts/menu.ttf" "fonts/title.ttf ui/fonts/title.ttf" "fonts/OFL.txt ui/fonts/OFL.txt" \
	"web/mark.svg ui/mark.svg" "web/mark-light.svg ui/mark-light.svg" "web/zyper.svg ui/zyper.svg" \
	"web/zyper-wrong.svg ui/zyper-wrong.svg" "web/zyper-land.svg ui/zyper-land.svg" \
	"fonts/menu.ttf $APP/res/font/lexend_regular.ttf" "fonts/title.ttf $APP/res/font/lexend_semibold.ttf" \
	"fonts/OFL.txt $APP/assets/licenses/OFL-Lexend.txt" "readme/lockup-light.png $APP/res/drawable-nodpi/zyper_lockup.png" \
	"readme/lockup.png $APP/res/drawable-night-nodpi/zyper_lockup.png" \
	"web/zyper.svg $APP/assets/zyper/zyper.svg" "web/zyper-wrong.svg $APP/assets/zyper/zyper-wrong.svg" \
	"web/zyper-land.svg $APP/assets/zyper/zyper-land.svg"; do
	set -- $pair
	if ! cmp -s "$RES/$1" "$2"; then
		echo "check-design: $2 differs from res/$1: copy it over" >&2
		fail=1
	fi
done
[ $fail = 0 ] && echo "check-design: the installers have ZyperOS's colors, fonts and marks"
# The site's 3D handhelds in ui/3d (the renderer, the models, their posters
# and screens, and the list): the site's own files, as they are
python3 tools/site-3d.py --check || fail=1
exit $fail
