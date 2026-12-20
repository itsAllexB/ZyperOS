#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-vendor-cores: mk/vendor-cores.sh on a scratch vendor/ of
# made-up cores. A handheld's payload takes every core in vendor/cores/, and
# then the ones built for its CPU (vendor/cores-<ZYDEV_CPU>/) over them: the
# Pixel 2 (cortex-a35) gets the A35 build of a core that has one and the
# common build of the rest, the Brick (cortex-a53) the common build where its
# CPU has none, and a device with no config/device file is refused.
set -u
cd "$(dirname "$0")/.."

D=build-native/vendor-cores
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }

rm -rf "$D"
mkdir -p "$D/vendor/cores" "$D/vendor/cores-cortex-a35" || exit 1
echo generic > "$D/vendor/cores/a_libretro.so"
echo generic > "$D/vendor/cores/b_libretro.so"
echo a35 > "$D/vendor/cores-cortex-a35/b_libretro.so"

# into DIR for DEVICE; the status of mk/vendor-cores.sh
copy() {
	rm -rf "$D/$2" && mkdir -p "$D/$2"
	sh mk/vendor-cores.sh "$1" "$D/vendor" "$D/$2" > "$D/out-$2" 2>&1
}

if copy pixel2 px2; then
	[ "$(cat "$D/px2/a_libretro.so" 2>/dev/null)" = generic ] &&
		ok "the Pixel 2 gets the common build of a core with no A35 build" ||
		bad "the Pixel 2's a_libretro.so is '$(cat "$D/px2/a_libretro.so" 2>/dev/null)'"
	[ "$(cat "$D/px2/b_libretro.so" 2>/dev/null)" = a35 ] &&
		ok "and the A35 build of one that has it" ||
		bad "the Pixel 2's b_libretro.so is '$(cat "$D/px2/b_libretro.so" 2>/dev/null)'"
else
	bad "the Pixel 2's copy failed: $(cat "$D/out-px2")"
fi

if copy brick brick; then
	[ "$(cat "$D/brick/b_libretro.so" 2>/dev/null)" = generic ] &&
		ok "the Brick (cortex-a53, no A53 build) gets the common one" ||
		bad "the Brick's b_libretro.so is '$(cat "$D/brick/b_libretro.so" 2>/dev/null)'"
else
	bad "the Brick's copy failed: $(cat "$D/out-brick")"
fi

copy nosuchdevice none && bad "a device with no config/device file is copied for" ||
	ok "a device with no config/device file is refused"

if [ $fails -gt 0 ]; then
	echo "check-vendor-cores: $fails failure(s)"
	exit 1
fi
echo "check-vendor-cores: ok"
