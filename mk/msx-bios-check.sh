#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# An MSX2 cartridge starts on a card with no MSX file of the player's own: the
# copy step of sd/zyperos/launch.sh itself fills an empty Bios/ from
# vendor/bluemsx, and tools/msx-bios-check.c plays a cartridge it writes on
# the blueMSX the card ships. Without those files the core refuses it.
#
#   sh mk/msx-bios-check.sh
#
# Run it when the core or the files change (mk/fetch-vendor.sh). Compiled and
# run in the checks' own Ubuntu (tools/merge-train.py's image, arm64 on an
# Apple Mac): the buildbot's blueMSX needs a newer glibc than the images the
# other cores are built in. A few seconds.
set -e

ROOT=$(cd "$(dirname "$0")/.." && pwd)
VENDOR=${ZYPEROS_VENDOR:-$ROOT/vendor}

command -v docker >/dev/null || { echo "need docker" >&2; exit 1; }
[ -f "$VENDOR/cores/bluemsx_libretro.so" ] && [ -f "$VENDOR/bluemsx/.pin" ] ||
	{ echo "no blueMSX or no files for it in $VENDOR: run mk/fetch-vendor.sh" >&2; exit 1; }
IMAGE=$(cd "$ROOT" && python3 -c '
import runpy, pathlib
print(runpy.run_path("tools/merge-train.py")["ubuntu_image"](pathlib.Path(".")))' | tail -n 1)

W=$(mktemp -d "${TMPDIR:-/tmp}/msx-bios-check.XXXXXX")
trap 'rm -rf "$W"' EXIT
mkdir -p "$W/card/ZyperOS" "$W/card/Bios" "$W/card/shared" "$W/empty" "$W/games"
cp -R "$VENDOR/bluemsx" "$W/card/ZyperOS/bluemsx"
cp "$VENDOR/cores/bluemsx_libretro.so" "$W/core.so"
{
	echo 'ZYPEROS_DIR=$1/ZyperOS BIOS_PATH=$1/Bios SHARED_USERDATA_PATH=$1/shared pin_new= pin_old='
	sed -n '/^msx_new=/,/^# One log per boot/p' "$ROOT/sd/zyperos/launch.sh" | sed '$d'
} > "$W/step.sh"
grep -q md5sum "$W/step.sh" || { echo "launch.sh's copy step is not where this looks for it" >&2; exit 1; }
sh "$W/step.sh" "$W/card"

docker run --rm --network none --platform linux/arm64 -v "$ROOT:/src:ro" -v "$W:/w" "$IMAGE" sh -c '
gcc -std=gnu11 -O1 -Wall -Wextra -Werror -D_GNU_SOURCE -I/src/diatom/src \
	-o /w/check /src/tools/msx-bios-check.c -ldl &&
/w/check /w/core.so /w/empty /w/card/Bios /w/games'
