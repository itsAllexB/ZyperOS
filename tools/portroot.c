/* SPDX-License-Identifier: GPL-3.0-only */
/* portroot: a port's program with a root of its own (src/portroot.h says
 * why), for launch.sh's run_port. Part of the image (plastron's package
 * zyperos puts it in /usr/lib/zyperos), as the root it is made from is.
 *
 *   portroot COMMAND [ARGS...]
 *
 * It makes a mount namespace for the command and execs it there, in the
 * folder it was started in, as the same process (launch.sh's PORT_PID and
 * the port's group stay its own). In it, / is an overlay: the image's
 * squashfs below, a tmpfs of PORTROOT_TMPFS_SIZE above, so statvfs("/")
 * says the tmpfs's room and a write to / goes to RAM. Every other mount is
 * moved across whole, with what is mounted on it: the card, the second card,
 * /tmp, /run, /dev, /proc, /sys, as they were and with their options (the
 * second card's nodev and nosuid among them). Nothing mounted in here goes
 * back out, so a port's runtime (a squashfs of PortMaster's libs) and its
 * folders bound into $HOME go with the namespace, when its last process
 * ends.
 *
 * The steps are bubblewrap's, which makes a new root from a running system
 * the same way: a tmpfs over /tmp in the namespace alone as the place to
 * build in, pivot_root into it so the old root, with every mount on it, is
 * a folder there; then the overlay, Batocera's initramfs's (lowerdir the
 * squashfs, upperdir and workdir in the tmpfs), each mount of the old root
 * moved onto it as that initramfs moves /dev, /proc and /sys, and
 * pivot_root into the overlay, the old root let go (pivot_root(2): "." for
 * both, then umount2 MNT_DETACH).
 *
 * The port's pad (src/portpad.h): where launch.sh names portkeys's copy of
 * the joypad (PORTPAD_ENV), the copy's nodes are bound where the joypad's
 * are and /dev/null over the copy's own, in here alone, so the port finds
 * one pad at the joypad's place while portkeys holds the joypad.
 *
 * A kernel without overlayfs (QEMU's stand-in for the Pixel 2, plastron's
 * board/qemu, has none) runs the command as before, on the image's own
 * root, and says so; any
 * other step that fails ends it with the step's error, and the port does
 * not start: launch.sh's log has the line. Root only, as mounts are. */
#define _GNU_SOURCE
#include "portroot.h"
#include "portpad.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

/* Where it builds: /tmp, under a tmpfs of its own in the namespace alone,
 * then the tmpfs's own folders once it is the root */
#define BUILD "/tmp"
#define OLD   "/old"
#define NEW   "/root"
#define UPPER "/upper"
#define WORK  "/work"
#define MOUNTINFO OLD "/proc/self/mountinfo"

static int fail(const char *step, const char *what)
{
	fprintf(stderr, "portroot: %s%s%s: %s\n", step, what ? " " : "", what ? what : "", strerror(errno));
	return 1;
}

/* A file of /proc, whole: its size is not known before it is read */
static char *slurp(const char *path)
{
	size_t cap = 16384, n = 0;
	char *buf = malloc(cap);
	int fd = open(path, O_RDONLY | O_CLOEXEC);

	if (!buf || fd < 0) {
		free(buf);
		if (fd >= 0) close(fd);
		return NULL;
	}
	for (;;) {
		ssize_t r;

		if (n + 1 >= cap) {
			char *more = realloc(buf, cap * 2);

			if (!more) break;
			buf = more;
			cap *= 2;
		}
		r = read(fd, buf + n, cap - 1 - n);
		if (r < 0 && errno == EINTR) continue;
		if (r <= 0) {
			close(fd);
			if (r < 0) {
				free(buf);
				return NULL;
			}
			buf[n] = '\0';
			return buf;
		}
		n += (size_t)r;
	}
	close(fd);
	free(buf);
	errno = ENOMEM;
	return NULL;
}

/* One mount of the old root, moved onto the same place in the new one */
static int move_one(const char *point, void *ctx)
{
	char to[PATH_MAX];
	const char *rel = point + strlen(OLD);

	(void)ctx;
	if (strncmp(point, OLD "/", strlen(OLD) + 1) != 0 ||
	    snprintf(to, sizeof to, NEW "%s", rel) >= (int)sizeof to) {
		errno = ENAMETOOLONG;
		fail("moving", point);
		return 1;
	}
	if (mount(point, to, NULL, MS_MOVE, NULL) != 0) {
		fail("moving", point);
		return 1;
	}
	return 0;
}

/* The port's pad (src/portroot.h, portroot_pad): the copy's node where the
 * joypad's is, /dev/null over the copy's own */
static int bind_pad(const char *real, const char *copy, void *ctx)
{
	(void)ctx;
	if (mount(copy, real, NULL, MS_BIND, NULL) != 0) {
		fail("the port's pad at", real);
		return 1;
	}
	if (mount("/dev/null", copy, NULL, MS_BIND, NULL) != 0) {
		fail("/dev/null over", copy);
		return 1;
	}
	return 0;
}

/* launch.sh's PORTPAD_ENV, bound in this namespace, which is made already;
 * the variable not left to the port. Non-zero where it failed: the port
 * would find the joypad, which portkeys holds and which says nothing,
 * before the copy, so it does not start (launch.sh's log has why) */
static int pad_hide(void)
{
	const char *spec = getenv(PORTPAD_ENV);
	char was[256];
	int r;

	if (!spec) return 0;
	snprintf(was, sizeof was, "%s", spec);
	unsetenv(PORTPAD_ENV);
	if (!was[0]) return 0;
	r = portroot_pad(was, bind_pad, NULL);
	if (r == PORTROOT_BADLINE) {
		fprintf(stderr, "portroot: %s is no pairs of nodes: \"%s\"\n", PORTPAD_ENV, was);
		return 1;
	}
	if (r < 0) return 1;
	fprintf(stderr, "portroot: the port reads portkeys's copy of the joypad (%s)\n", was);
	return 0;
}

static int pivot(const char *new_root, const char *put_old)
{
	return (int)syscall(SYS_pivot_root, new_root, put_old);
}

int main(int argc, char **argv)
{
	char cwd[PATH_MAX], opts[64];
	struct stat root;
	char *text;
	int old, r;

	if (argc < 2) {
		fprintf(stderr, "usage: portroot COMMAND [ARGS...]\n");
		return 2;
	}
	/* The port's folder, which launch.sh's cd made the working one */
	if (!getcwd(cwd, sizeof cwd)) return fail("the working folder", NULL);
	text = slurp("/proc/filesystems");
	if (!text) return fail("reading", "/proc/filesystems");
	if (!portroot_has_overlay(text)) {
		fprintf(stderr, "portroot: no overlayfs in this kernel: / stays the image's own, read-only\n");
		free(text);
		/* The port's pad all the same, in a namespace of its own */
		if (getenv(PORTPAD_ENV) && *getenv(PORTPAD_ENV)) {
			if (unshare(CLONE_NEWNS) != 0) return fail("a mount namespace", NULL);
			if (mount(NULL, "/", NULL, MS_REC | MS_SLAVE, NULL) != 0) return fail("making / a slave", NULL);
			if (pad_hide() != 0) return 1;
		}
		unsetenv(PORTPAD_ENV);
		execvp(argv[1], argv + 1);
		return fail("starting", argv[1]);
	}
	free(text);
	if (stat("/", &root) != 0) return fail("reading", "/");

	if (unshare(CLONE_NEWNS) != 0) return fail("a mount namespace", NULL);
	/* Nothing mounted in here goes out, and what init mounts later comes in
	 * where it can (systemd's and bubblewrap's MS_SLAVE; init's mounts are
	 * private here, which makes them private in here too) */
	if (mount(NULL, "/", NULL, MS_REC | MS_SLAVE, NULL) != 0) return fail("making / a slave", NULL);
	snprintf(opts, sizeof opts, "size=%s,mode=0755", PORTROOT_TMPFS_SIZE);
	if (mount("tmpfs", BUILD, "tmpfs", 0, opts) != 0) return fail("a tmpfs on", BUILD);
	if (mkdir(BUILD OLD, 0755) != 0 || mkdir(BUILD NEW, 0755) != 0 ||
	    mkdir(BUILD UPPER, 0755) != 0 || mkdir(BUILD WORK, 0700) != 0)
		return fail("folders in the tmpfs on", BUILD);
	/* The root's own owner and mode, which the overlay's / takes from its
	 * upper folder */
	if (chown(BUILD UPPER, root.st_uid, root.st_gid) != 0 ||
	    chmod(BUILD UPPER, root.st_mode & 07777) != 0)
		return fail("the mode of", BUILD UPPER);
	/* The tmpfs is the root, the old one a folder in it */
	if (chdir(BUILD) != 0 || pivot(".", OLD + 1) != 0 || chdir("/") != 0)
		return fail("pivot_root into the tmpfs", NULL);

	if (mount("overlay", NEW, "overlay", 0,
	          "lowerdir=" OLD ",upperdir=" UPPER ",workdir=" WORK) != 0)
		return fail("the overlay on", NEW);
	/* Every mount on the old root, onto the new one: those on them come
	 * along. /proc is one of them, so read where it is now; opened now, its
	 * mount points are this root's (the kernel takes the reader's root as
	 * the file opens) */
	if (!(text = slurp(MOUNTINFO))) return fail("reading", MOUNTINFO);
	old = portroot_id(text, OLD);
	if (old < 0) {
		errno = ENOENT;
		free(text);
		return fail("the old root in /proc/self/mountinfo", NULL);
	}
	r = portroot_children(text, old, move_one, NULL);
	free(text);
	/* move_one said which, and why */
	if (r == PORTROOT_STOPPED) return 1;
	if (r < 0) {
		errno = EINVAL;
		return fail("reading", MOUNTINFO);
	}
	if (umount2(OLD, MNT_DETACH) != 0) return fail("letting go of the old root", NULL);
	/* Into the overlay; the tmpfs, on top of it after pivot_root, let go
	 * (the overlay keeps its upper folder) */
	if (chdir(NEW) != 0 || pivot(".", ".") != 0) return fail("pivot_root into the overlay", NULL);
	if (umount2(".", MNT_DETACH) != 0) return fail("letting go of the tmpfs", NULL);
	if (pad_hide() != 0) return 1;
	if (chdir(cwd) != 0) return fail("the working folder", cwd);
	execvp(argv[1], argv + 1);
	return fail("starting", argv[1]);
}
