#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# build.sh: the tuning rig's two programs for the handheld (tools/tune/README.md).
#
#   tools/tune/build.sh [OUT]      into OUT (tools/tune/build): zytune and
#                                  zyperos_tune.so, for a 64-bit ARM Linux
#
# Neither needs anything of the system's but its C library, so any compiler
# for aarch64 Linux builds them, with no SDK of plastron's:
#
#   TUNE_CC="aarch64-linux-gnu-gcc"     a distribution's cross compiler
#   TUNE_CC="zig cc"                    Zig's, which this script gives the
#                                       targets itself: an old glibc's symbols
#                                       for the plugin, so every system's
#                                       loads it, and musl for zytune, static
#
# With no TUNE_CC: aarch64-linux-gnu-gcc when there is one, else zig.
# zytune is linked static, so it runs whatever the system's libraries are;
# the plugin is loaded by the system's alsa-lib and uses only libc and libm.
set -eu

HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/../.." && pwd)
OUT=${1:-$HERE/build}
LADSPA=$REPO/plastron/buildroot/package/zyperos-eq/src
FLAGS="-O2 -s -Wall -Wextra -I$REPO/src -I$LADSPA"

if [ -z "${TUNE_CC:-}" ]; then
	if command -v aarch64-linux-gnu-gcc > /dev/null 2>&1; then
		TUNE_CC=aarch64-linux-gnu-gcc
	elif command -v zig > /dev/null 2>&1; then
		TUNE_CC="zig cc"
	else
		echo "build.sh: no compiler for aarch64 Linux: set TUNE_CC (aarch64-linux-gnu-gcc, or \"zig cc\")" >&2
		exit 1
	fi
fi

mkdir -p "$OUT"
case $TUNE_CC in
*zig*)
	$TUNE_CC -target aarch64-linux-gnu.2.28 $FLAGS -fPIC -shared -o "$OUT/zyperos_tune.so" "$HERE/zyperos_tune.c" -lm
	$TUNE_CC -target aarch64-linux-musl $FLAGS -static -o "$OUT/zytune" "$HERE/zytune.c" -lm
	;;
*)
	$TUNE_CC $FLAGS -fPIC -shared -o "$OUT/zyperos_tune.so" "$HERE/zyperos_tune.c" -lm
	$TUNE_CC $FLAGS -static -o "$OUT/zytune" "$HERE/zytune.c" -lm
	;;
esac
cp "$HERE/tune.sh" "$OUT/tune.sh"
echo "build.sh: $OUT/zytune, $OUT/zyperos_tune.so and $OUT/tune.sh ($TUNE_CC)"
