/* SPDX-License-Identifier: GPL-3.0-only */
/* A port's own root (tools/portroot.c): the parts of it that are plain text,
 * so that a computer checks them (tools/portroot-check.c). Which mounts hang
 * on a mount, read from /proc/self/mountinfo, and whether the kernel has
 * overlayfs, read from /proc/filesystems.
 *
 * Why a port has a root of its own: every ZyperOS image's / is a read-only
 * squashfs, so statvfs("/") says 0 bytes free, and a game that asks the root
 * folder for room before it saves (The Simpsons Hit & Run's "insufficient
 * storage" with 17 GB free on the card) refuses to save. The port's / is the
 * image's root under a tmpfs, an overlay as Batocera's and Knulli's whole
 * system is (their initramfs: squashfs below, a 256 MB tmpfs above, the
 * other mounts moved over), here in the port's mount namespace alone: the
 * launcher, Diatom and what init starts see the image's own root, as before.
 * What a port writes in / is in RAM and goes when it ends; the card, /tmp,
 * /dev, /proc, /sys, /run and every other mount are the same mounts, moved
 * across, their options as they were. */
#ifndef PORTROOT_H
#define PORTROOT_H

#include <stdbool.h>
#include <stddef.h>

/* The tmpfs under the port's root: Knulli's size for its whole system's, on
 * handhelds of 1 GB as ours are. tmpfs takes RAM only as it fills, so this is
 * the room statvfs("/") says and the most a port can put there, not what it
 * costs; a port that writes nothing in / takes a few pages. */
#define PORTROOT_TMPFS_SIZE "256m"

/* One line of /proc/self/mountinfo: the mount's id, its parent's and its
 * mount point, the kernel's octal escapes in it turned back (\040 a space,
 * \011 a tab, \012 a new line, \134 a backslash). False for a line that is
 * not one, or a mount point longer than cap - 1. */
bool portroot_line(const char *line, int *id, int *parent, char *point, size_t cap);

/* The id of the mount at point in mountinfo's text, the last listed of
 * those there (the one on top); -1 when there is none. */
int portroot_id(const char *mountinfo, const char *point);

/* Each mount whose parent is the mount parent, in the order mountinfo lists
 * them: each one's mount point to fn, which returns 0 to go on. How many
 * there were; PORTROOT_STOPPED where fn stopped it, PORTROOT_BADLINE for a
 * line that is not one. A mount on top of one of them is that one's child,
 * not parent's, and goes with it. */
#define PORTROOT_BADLINE (-1)
#define PORTROOT_STOPPED (-2)
int portroot_children(const char *mountinfo, int parent,
                      int (*fn)(const char *point, void *ctx), void *ctx);

/* Whether /proc/filesystems' text names overlayfs ("nodev\toverlay") */
bool portroot_has_overlay(const char *filesystems);

/* The port's pad (src/portpad.h, tools/pkcopy.h): launch.sh's PORTPAD_ENV,
 * pairs "REAL=COPY" separated by spaces, each the joypad's node and
 * portkeys's copy of it, both under /dev/input/ and of letters and digits
 * there. In the port's namespace the copy's node is bound where the
 * joypad's is, so the port reads the copy at the joypad's place, and
 * /dev/null over the copy's own, so it finds one pad, not two. Each pair to
 * fn, which returns 0 to go on. How many; PORTROOT_BADLINE for text that is
 * not such pairs (and fn called for none of them), PORTROOT_STOPPED where
 * fn stopped it. NULL or "" is none. */
#define PORTROOT_PAD_DIR "/dev/input/"
#define PORTROOT_PAD_MAX 4
int portroot_pad(const char *spec, int (*fn)(const char *real, const char *copy, void *ctx), void *ctx);

#endif
