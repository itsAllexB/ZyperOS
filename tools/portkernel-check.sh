#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-portkernel: the kernel of every handheld whose ZyperOS runs
# ports (HAS_PORTS=1 in its sd/<device>/device.sh) mounts PortMaster's
# runtimes. Each handheld in config/handhelds, by the image it runs: a
# handheld another's image carries (a line "id image" there) is read from
# that image's folder and flavor.
#
# A port that needs a runtime (Mono, Godot, Solarus, Westonpack...) mounts
# PortMaster/libs/<runtime>.squashfs, a file on the card, so through a loop
# device, which BusyBox's mount sets up by itself. A kernel without the loop
# driver fails that mount, "mount: can't setup loop device: No such device
# or address", and the port stops where it runs the runtime: Ocean's Heart
# said "solarus-1.6.5: command not found" on a Smart Pro with 1.1.1-rc.11,
# whose kernel is the Brick's, which lost the driver in its trim (patch
# 0019) while the Brick ran no ports. And the kernel must read the file:
# squashfs, with gzip, mksquashfs's default and Westonpack's runtime's
# (weston_pkg_0.2), where the Brick's had LZ4 alone, for its root (0033).
#
# And a port's own root (tools/portroot.c, src/portroot.h): the image's
# squashfs under a tmpfs, an overlay, so a game asking / for room before it
# saves is not told the squashfs's 0. overlayfs built in (portroot asks
# /proc/filesystems, and nothing loads a module for it), tmpfs, and tmpfs's
# xattrs, where overlayfs keeps its whiteouts' and opaque folders' marks.
# The Brick's patches before 0066 (the trim's kernel) fail on overlayfs and
# the xattrs, which TMPFS_POSIX_ACL selected there but no line said.
#
# Each option must be set in so many words, "=y" as the last word on it in
# the config the device's kernel is built from (a defconfig line left to the
# kernel's default does not count). That config is found from the device's
# flavor as plastron's scripts find it (tools/kernelcfg.sh): on the A133,
# <board>_defconfig as the Brick's kernel patches, then the board's own,
# leave it; else the custom config file its Buildroot config names, with the
# kernel fragments it names merged over it. A device with ports whose kernel
# config is not found that way fails. Then the Brick's patches as
# 1.1.1-rc.11 built its kernel (all before 0051) fail on the loop driver and
# gzip, and on nothing else.
set -u
cd "$(dirname "$0")/.."
PLASTRON_BOARDS=plastron/buildroot/board
. plastron/scripts/flavor.sh
. tools/kernelcfg.sh
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT

# What a runtime's mount needs of the kernel
NEEDS="BLK_DEV_LOOP SQUASHFS SQUASHFS_ZLIB"
# What a port's own root needs of it
ROOT_NEEDS="OVERLAY_FS TMPFS TMPFS_XATTR"

# missing CONFIGS...: each option of NEEDS whose last word in the configs,
# in their order, is not "=y"
missing() {
	# shellcheck disable=SC2086 # NEEDS, one option a word
	kernel_unset $NEEDS -- "$@"
}
# root_missing CONFIGS...: the same for ROOT_NEEDS
root_missing() {
	# shellcheck disable=SC2086 # ROOT_NEEDS, one option a word
	kernel_unset $ROOT_NEEDS -- "$@"
}

echo "the kernel of each device that runs ports mounts PortMaster's runtimes ($NEEDS)"
echo "and makes a port's own root ($ROOT_NEEDS)"
# Every handheld in config/handhelds, by the image it runs: its own, or the
# one config/handhelds says carries it (a line "id image"), whose card folder
# (sd/<image>/device.sh) says whether it runs ports and whose flavor gives
# its kernel
seen=0
for name in $(kernel_handhelds); do
	img=$(handheld_image "$name")
	grep -Eq '^HAS_PORTS=1([[:space:]]|$)' "sd/$img/device.sh" 2>/dev/null || continue
	seen=$((seen + 1))
	if ! kernel_configs "$name" "$T"; then
		bad "$name runs ports, and $KWHY"
		continue
	fi
	# shellcheck disable=SC2086 # paths of plastron's, no spaces
	miss=$(missing $KCFG)
	if [ -z "$miss" ]; then
		ok "$name's kernel ($KWHAT) has loop devices, squashfs and its gzip"
	else
		bad "$name runs ports, and its kernel ($KWHAT) lacks:$miss"
	fi
	# shellcheck disable=SC2086 # paths of plastron's, no spaces
	miss=$(root_missing $KCFG)
	if [ -z "$miss" ]; then
		ok "$name's kernel ($KWHAT) has overlayfs over tmpfs, with tmpfs's xattrs, for a port's root"
	else
		bad "$name runs ports, and its kernel ($KWHAT) lacks for a port's root:$miss"
	fi
done
[ "$seen" -gt 0 ] || bad "no handheld in config/handhelds runs ports (HAS_PORTS=1 in sd/<id>/device.sh): this check read no kernel"

# The Brick's kernel as 1.1.1-rc.11 built it: fails on those two alone
if f=$(kernel_a133 brick "$T/rc11" 0051-); then
	miss=$(missing "$f")
	if [ "$miss" = " BLK_DEV_LOOP SQUASHFS_ZLIB" ]; then
		ok "the Brick's kernel as 1.1.1-rc.11 built it (its patches before 0051): fails on the loop driver and gzip"
	else
		bad "the Brick's kernel as 1.1.1-rc.11 built it lacks '$miss', not ' BLK_DEV_LOOP SQUASHFS_ZLIB'"
	fi
else
	bad "the Brick's kernel patches before 0051 do not apply"
fi

# The Brick's kernel before a port had a root of its own: fails on
# overlayfs, which the trim took out, and on the xattrs no line said
if f=$(kernel_a133 brick "$T/before-root" 0066-); then
	miss=$(root_missing "$f")
	if [ "$miss" = " OVERLAY_FS TMPFS_XATTR" ]; then
		ok "the Brick's kernel before its patch 0066: fails on overlayfs and tmpfs's xattrs"
	else
		bad "the Brick's kernel before its patch 0066 lacks '$miss', not ' OVERLAY_FS TMPFS_XATTR'"
	fi
else
	bad "the Brick's kernel patches before 0066 do not apply"
fi
# The Pixel 2's linux.config is made from its fragment of changes
# (scripts/kernel-config.sh): overlayfs said there, so the next make
# kernel-config keeps it whatever ROCKNIX's config does
grep -q '^CONFIG_OVERLAY_FS=y$' plastron/buildroot/board/px2/linux-px2.config &&
	ok "the Pixel 2's fragment of changes says CONFIG_OVERLAY_FS=y (board/px2/linux-px2.config)" ||
	bad "board/px2/linux-px2.config does not say CONFIG_OVERLAY_FS=y"

# A handheld whose motor is a plain line gives ports rumble through a virtual
# pad's force feedback (tools/pkmotor.h). Linux before 4.14 hangs a CPU when
# such a pad goes away while a port holds an effect, so the A133's 4.9 kernel
# has uinput's later code (the Brick's patches, which the Smart Pro's kernel
# applies too)
if grep -q 'pkdev_motor = &' tools/pkdev_brick.c; then
	cat plastron/buildroot/board/brick/linux/patches/*.patch > "$T/a133"
	grep -q '^+	init_completion(&request->done);$' "$T/a133" &&
		grep -q '^+		dev->flush = uinput_dev_flush;$' "$T/a133" &&
		! grep -q '^+	complete(&request->done);$' "$T/a133" &&
		grep -q '^+module_param(ff_safe, bool, 0444);$' "$T/a133" &&
		grep -q '/uinput/parameters/ff_safe"$' tools/pkcopy.h &&
		ok "the A133's uinput takes a pad with force feedback away safely, and says so to portkeys (ff_safe)" ||
		bad "the A133's kernel hangs when a pad with force feedback goes away: no rumble for ports there without the fix"
fi

echo "portkernel: $fails failed"
[ "$fails" = 0 ]
