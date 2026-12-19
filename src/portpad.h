/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_PORTPAD_H
#define ZYPEROS_PORTPAD_H

/* The port's pad: portkeys's copy of the joypad, which a port reads while
 * portkeys holds the joypad itself (tools/pkcopy.h). It has the joypad's name
 * and ids, so a port's mappings fit it; its phys is this, so ZyperOS's own
 * readers of the joypad (the launcher over a port, for its in-game menu)
 * pass over it and find the joypad. */
#define PORTPAD_PHYS "zyperos/port-pad"

/* The environment's name for the copy's nodes, from launch.sh to
 * tools/portroot.c: "REAL=COPY" pairs (src/portroot.h, portroot_pad) */
#define PORTPAD_ENV "ZYPEROS_PORT_PAD"

#ifdef __linux__
#include <linux/input.h>
#include <stdbool.h>
#include <string.h>
#include <sys/ioctl.h>

/* Whether the input device open as `fd` is the port's pad */
static inline bool portpad_is_copy(int fd)
{
	char phys[64] = "";

	return ioctl(fd, EVIOCGPHYS(sizeof phys - 1), phys) >= 0 && !strcmp(phys, PORTPAD_PHYS);
}
#endif

#endif
