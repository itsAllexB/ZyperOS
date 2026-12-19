/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-portroot's first half: a port's own root's plain-text parts
 * (src/portroot.h), on text as the kernel writes it. /proc/self/mountinfo
 * as tools/portroot.c would read it after its first pivot_root, made after
 * an R36S's mounts (the tmpfs it builds in at /, the image's squashfs at
 * /old with the handheld's mounts on it, the overlay at /root): the mounts to move are the
 * squashfs's own, each once, in order, and none of those on them (devpts on
 * /dev, a port's runtime on the card) nor the tmpfs's; a mount point's
 * escapes turned back (a folder with a space, a tab, a backslash);
 * a line that is not one stops it. /proc/filesystems with and without
 * overlayfs, and with a name that only starts or ends like it. */
#include "portroot.h"

#include <stdio.h>
#include <string.h>

static int fails;

static void check(int ok, const char *what)
{
	printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) fails++;
}

/* After the first pivot_root: 300 the tmpfs, 23 the old root (the image's
 * squashfs, on the kernel's first mount 1), and what was on it */
static const char R36S[] =
	"1 1 0:2 / / rw - rootfs rootfs rw\n"
	"23 1 179:4 / /old ro,relatime - squashfs /dev/root ro\n"
	"300 1 0:40 / / rw - tmpfs tmpfs rw,size=262144k,mode=755\n"
	"24 23 0:5 / /old/dev rw,relatime - devtmpfs devtmpfs rw,size=480000k,nr_inodes=120000,mode=755\n"
	"25 23 0:21 / /old/proc rw,relatime - proc proc rw\n"
	"26 24 0:22 / /old/dev/pts rw,relatime - devpts devpts rw,gid=5,mode=620,ptmxmode=666\n"
	"27 24 0:23 / /old/dev/shm rw,relatime - tmpfs tmpfs rw,mode=777\n"
	"28 23 0:24 / /old/tmp rw,relatime - tmpfs tmpfs rw\n"
	"29 23 0:25 / /old/run rw,nosuid,nodev,relatime - tmpfs tmpfs rw,mode=755\n"
	"30 23 0:20 / /old/sys rw,relatime - sysfs sysfs rw\n"
	"31 23 179:5 / /old/mnt/SDCARD rw,noatime - exfat /dev/mmcblk0p5 rw,iocharset=utf8\n"
	"32 23 179:33 / /old/mnt/SDCARD2 rw,nosuid,nodev,noatime - vfat /dev/mmcblk1p1 rw,utf8\n"
	"33 31 7:0 / /old/mnt/SDCARD/Roms/Ports/PortMaster/libs/mono rw,relatime - squashfs /dev/loop0 ro\n"
	"34 23 179:4 / /old/mnt/Games\\040and\\011more\\134x rw - squashfs /dev/root ro\n"
	"301 300 0:41 / /root rw,relatime - overlay overlay rw,lowerdir=/old,upperdir=/upper,workdir=/work\n";

struct got {
	char points[16][256];
	int n;
	int stop_at;
};

static int note(const char *point, void *ctx)
{
	struct got *g = ctx;

	if (g->n < 16) snprintf(g->points[g->n], sizeof g->points[0], "%s", point);
	g->n++;
	return g->stop_at && g->n == g->stop_at;
}

struct pads {
	char real[8][64], copy[8][64];
	int n, stop_at;
};

static int pad_note(const char *real, const char *copy, void *ctx)
{
	struct pads *g = ctx;

	if (g->n < 8) {
		snprintf(g->real[g->n], sizeof g->real[0], "%s", real);
		snprintf(g->copy[g->n], sizeof g->copy[0], "%s", copy);
	}
	g->n++;
	return g->stop_at && g->n == g->stop_at;
}

int main(void)
{
	static const char *const want[] = {
		"/old/dev", "/old/proc", "/old/tmp", "/old/run", "/old/sys",
		"/old/mnt/SDCARD", "/old/mnt/SDCARD2", "/old/mnt/Games and\tmore\\x",
	};
	const int nwant = (int)(sizeof want / sizeof want[0]);
	struct got g = { .n = 0, .stop_at = 0 };
	char point[64];
	int id, parent, r, i, same;

	printf("the mounts on the old root, from /proc/self/mountinfo\n");
	check(portroot_id(R36S, "/old") == 23, "the old root is found by its mount point");
	check(portroot_id(R36S, "/") == 300, "of two at one mount point, the one on top (the last listed)");
	check(portroot_id(R36S, "/nowhere") == -1, "none at a mount point with nothing on it");
	r = portroot_children(R36S, 23, note, &g);
	same = r == nwant && g.n == nwant;
	for (i = 0; same && i < nwant; i++) same = strcmp(g.points[i], want[i]) == 0;
	check(same, "each mount of the old root's own, once, in order; none on them (devpts, shm, a runtime) and none of the tmpfs's");
	if (!same)
		for (i = 0; i < g.n && i < 16; i++) printf("       got %s\n", g.points[i]);
	check(portroot_children(R36S, 300, note, &(struct got){ .n = 0, .stop_at = 0 }) == 1,
	      "the tmpfs's one: the overlay, never moved");
	g.n = 0;
	g.stop_at = 3;
	check(portroot_children(R36S, 23, note, &g) == PORTROOT_STOPPED && g.n == 3,
	      "a move that fails stops it there (PORTROOT_STOPPED)");
	check(portroot_children("23 1 179:4 / /old ro - squashfs /dev/root ro\nnot a line\n", 23, note,
	                        &(struct got){ .n = 0, .stop_at = 0 }) == PORTROOT_BADLINE,
	      "a line that is not one stops it (PORTROOT_BADLINE)");

	printf("one line\n");
	check(portroot_line("36 35 98:0 /mnt1 /mnt2 rw,noatime master:1 - ext3 /dev/root rw\n",
	                    &id, &parent, point, sizeof point) &&
	      id == 36 && parent == 35 && strcmp(point, "/mnt2") == 0,
	      "the kernel's own example (proc(5)): 36, 35, /mnt2");
	check(portroot_line("40 23 0:1 / /a\\040b\\134c - tmpfs t rw", &id, &parent, point, sizeof point) &&
	      strcmp(point, "/a b\\c") == 0, "\\040 a space, \\134 a backslash");
	check(!portroot_line("40 23 0:1 / /0123456789 - tmpfs t rw", &id, &parent, point, 8),
	      "a mount point longer than its room is no line");
	check(!portroot_line("4x 23 0:1 / /a - tmpfs t rw", &id, &parent, point, sizeof point) &&
	      !portroot_line("40 23 0:1 /", &id, &parent, point, sizeof point) &&
	      !portroot_line("40 23 0:1 / relative - tmpfs t rw", &id, &parent, point, sizeof point),
	      "a number that is not one, a short line, a mount point not from /: none a line");

	printf("overlayfs in /proc/filesystems\n");
	check(portroot_has_overlay("nodev\tsysfs\nnodev\ttmpfs\n\tsquashfs\nnodev\toverlay\n\texfat\n"),
	      "a list with it");
	check(portroot_has_overlay("nodev\tsysfs\nnodev\toverlay"), "the last line, with no new line after it");
	check(!portroot_has_overlay("nodev\tsysfs\nnodev\ttmpfs\n\tsquashfs\n\tvfat\n\texfat\n"),
	      "a list without it, as 1.1.2's kernels have");
	check(!portroot_has_overlay("nodev\toverlayfs\nnodev\tmyoverlay\n"),
	      "a name that only starts or ends like it");


	printf("the port's pad (launch.sh's ZYPEROS_PORT_PAD, portkeys's copy of the joypad)\n");
	{
		struct pads got;
		int r;

		memset(&got, 0, sizeof got);
		r = portroot_pad("/dev/input/event3=/dev/input/event5 /dev/input/js0=/dev/input/js1", pad_note, &got);
		check(r == 2 && got.n == 2 && !strcmp(got.real[0], "/dev/input/event3") &&
		      !strcmp(got.copy[0], "/dev/input/event5") && !strcmp(got.real[1], "/dev/input/js0") &&
		      !strcmp(got.copy[1], "/dev/input/js1"),
		      "the R36S's: the joypad's event3 and js0, the copy's event5 and js1, in order");
		memset(&got, 0, sizeof got);
		check(portroot_pad("/dev/input/event2=/dev/input/event4", pad_note, &got) == 1 && got.n == 1,
		      "an event node alone, where the copy has no jsN");
		memset(&got, 0, sizeof got);
		check(portroot_pad("", pad_note, &got) == 0 && portroot_pad(NULL, pad_note, &got) == 0 &&
		      portroot_pad("   ", pad_note, &got) == 0 && got.n == 0,
		      "none: nothing bound (portkeys made no copy)");
		static const char *const BAD[] = {
			"/dev/input/event3",                                   /* no copy */
			"/dev/input/event3=/dev/null",                         /* not under /dev/input */
			"/dev/input/event3=/dev/input/../sda",                 /* out of it */
			"/etc/passwd=/dev/input/event5",
			"/dev/input/event3=/dev/input/event3",                 /* itself */
			"/dev/input/event3=/dev/input/event5 /dev/input/js0", /* the second pair broken */
			"/dev/input/Event3=/dev/input/event5",
			"/dev/input/e1=/dev/input/e2 /dev/input/e3=/dev/input/e4 /dev/input/e5=/dev/input/e6 "
			"/dev/input/e7=/dev/input/e8 /dev/input/e9=/dev/input/e10",  /* more than 4 */
			NULL
		};
		int bad_ok = 1;

		for (int i = 0; BAD[i]; i++) {
			memset(&got, 0, sizeof got);
			if (portroot_pad(BAD[i], pad_note, &got) != PORTROOT_BADLINE || got.n != 0) {
				printf("       taken: \"%s\"\n", BAD[i]);
				bad_ok = 0;
			}
		}
		check(bad_ok, "text that is not such pairs binds nothing, not even its good first pair");
		memset(&got, 0, sizeof got);
		got.stop_at = 1;
		check(portroot_pad("/dev/input/event3=/dev/input/event5 /dev/input/js0=/dev/input/js1", pad_note, &got) ==
		              PORTROOT_STOPPED && got.n == 1,
		      "a bind that fails stops it there");
	}

	printf("portroot: %d failed\n", fails);
	return fails != 0;
}
