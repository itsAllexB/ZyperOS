#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-vk-calls: the PSP core's copy of Diatom's Vulkan calls
# (libretro/diatom_vk.h, new in mk/patches/ppsspp-shared-swapchain.patch)
# is diatom/src/diatom_vk.h line for line. The two sides agree on the calls'
# numbers and on struct diatom_vk_images' layout only through that copy, and
# a copy nothing compares goes stale without a sound: a field added on one
# side would hand Diatom a list it reads wrong.
set -u
cd "$(dirname "$0")/.."
P=mk/patches/ppsspp-shared-swapchain.patch
H=diatom/src/diatom_vk.h
[ -f "$P" ] || { echo "check-vk-calls: no $P"; exit 1; }
copy=$(awk '/^diff --git a\/libretro\/diatom_vk.h /{on=1; next} /^diff --git /{on=0} on && /^\+/ && !/^\+\+\+ /{print substr($0, 2)}' "$P")
if [ -z "$copy" ]; then
	echo "check-vk-calls: FAIL $P adds no libretro/diatom_vk.h"
	exit 1
fi
if [ "$copy" != "$(cat "$H")" ]; then
	echo "check-vk-calls: FAIL the core's libretro/diatom_vk.h is not $H:"
	printf '%s\n' "$copy" | diff "$H" - | head -20
	exit 1
fi
echo "check-vk-calls: ok, the core's copy is $H"
