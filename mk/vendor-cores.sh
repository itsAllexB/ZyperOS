#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The cores a handheld's payload gets: every core in VENDOR/cores/, then the
# ones built for its CPU, VENDOR/cores-<ZYDEV_CPU>/ (config/device/DEVICE.mk),
# over them. A core is built for each CPU where that pays: the PSP's PPSSPP,
# tuned for the Cortex-A35, A53 or A55 it runs on, with Vulkan in the builds
# whose handhelds have it (mk/build-ppsspp.sh). Every other core is one build
# for all of them.
#
#   sh mk/vendor-cores.sh DEVICE VENDOR DEST
#
# tools/vendor-cores-check.sh checks it.
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
DEVICE=$1 VENDOR=$2 DEST=$3
DEVFILE=$ROOT/config/device/$DEVICE.mk
[ -f "$DEVFILE" ] || { echo "vendor-cores: unknown DEVICE $DEVICE (no config/device/$DEVICE.mk)" >&2; exit 1; }
CPU=$(sed -n 's/^ZYDEV_CPU = *//p' "$DEVFILE")
[ -n "$CPU" ] || { echo "vendor-cores: config/device/$DEVICE.mk names no ZYDEV_CPU" >&2; exit 1; }
cp "$VENDOR/cores/"*.so "$DEST/"
for so in "$VENDOR/cores-$CPU/"*.so; do
	if [ -f "$so" ]; then cp "$so" "$DEST/"; fi
done
