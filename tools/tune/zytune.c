/* SPDX-License-Identifier: GPL-3.0-only */
/* zytune: the handheld's end of the tuning rig (tools/tune/README.md).
 *
 *   zytune init                 the settings' file made if it is not there
 *                               (bypassed), and its settings printed
 *   zytune show                 the settings, one line
 *   zytune set N1 ... N46       the settings, at once (eqtune.h's tune_to_nums)
 *   zytune load FILE            a profile's settings (src/eqtune_profile.h),
 *                               the chain on
 *   zytune profile [NAME]       the settings as a profile's text
 *   zytune watch                the headphone jack watched: the chain held
 *                               while headphones are in
 *   zytune serve                the settings from stdin as they come, the
 *                               meters to stdout 20 times a second
 *   zytune initns COMMAND ...   a command in init's mount namespace
 *
 * It keeps src/eqtune.h's tune_share (/run/zyperos/eqtune, or
 * $ZYPEROS_EQTUNE_FILE) for whatever runs the chain: the rig's plugin
 * (zyperos_tune.c) maps the same file and reads it once a period.
 *
 * `serve` is what the computer's bridge (bridge.py) runs over SSH, and it
 * speaks lines of text:
 *
 *   in   P n1 ... n46    the settings (numbers, as `set`)
 *        G               say the settings again
 *        Q               end
 *   out  H zytune 1 PATH once, as it starts
 *        P n1 ... n46    the settings in force: as it starts, and after G
 *        M beat rate in out gr lim hold
 *                        the meters: periods played so far, the rate, the
 *                        peaks in and out (dB of full scale), the
 *                        compressor's and the limiter's reduction (dB),
 *                        and 1 while headphones hold the chain off
 *        E why           a line it could not take
 *
 * The meters fall here: each chain leaves a peak only when it is over what
 * the file has, and every 50 ms this lets the levels down 1.5 dB and the
 * reductions 1 dB, so what is read is a peak with a fall, as a meter's
 * needle has. It ends when stdin does (the SSH session's end), and the
 * settings stay as they were.
 *
 * `watch` is what keeps a speaker's tuning the speaker's. The codec's one
 * device is the speaker and the jack both, so nothing in ALSA says which is
 * heard; the kernel says it as a switch, SW_HEADPHONE_INSERT, on the codec's
 * input device, which is what the launcher reads too (src/audioout.h). This
 * finds the input device that has that switch, asks its state once, and then
 * sleeps in read() until the kernel reports a change: no polling. The state
 * goes into the file's `hold`, which the chain reads. A handheld with no
 * such switch has nothing to watch, and it says so and ends.
 *
 * `initns` is tools/initns.c's one call, here so the rig is one program: on
 * a release image Developer Mode's SSH has a mount namespace of its own
 * (src/sshlink.c), and tune.sh's bind over /etc/asound.conf has to be made
 * where the launcher sees it. */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <linux/input.h>

#include "eqtune.h"
#include "eqtune_profile.h"

#define TICK_MS 50

static const char *share_path(void)
{
	const char *e = getenv("ZYPEROS_EQTUNE_FILE");

	return e && *e ? e : TUNE_SHARE_PATH;
}

/* The file mapped; made, and its folder, when `create`. One that is not a
 * tuning's yet starts bypassed. */
static volatile tune_share *share_open(int create)
{
	const char *path = share_path();
	volatile tune_share *s;
	struct stat st;
	void *m;
	int fd;

	if (create) {
		char dir[256];
		const char *slash = strrchr(path, '/');

		if (slash && slash != path && (size_t)(slash - path) < sizeof dir) {
			memcpy(dir, path, (size_t)(slash - path));
			dir[slash - path] = '\0';
			if (mkdir(dir, 0755) != 0 && errno != EEXIST) {
				fprintf(stderr, "zytune: %s: %s\n", dir, strerror(errno));
				return NULL;
			}
		}
	}
	fd = open(path, O_RDWR | O_CLOEXEC | (create ? O_CREAT : 0), 0666);
	if (fd < 0) {
		fprintf(stderr, "zytune: %s: %s\n", path, strerror(errno));
		return NULL;
	}
	if (fstat(fd, &st) != 0 || (st.st_size < (off_t)sizeof(tune_share) &&
	                            (!create || ftruncate(fd, sizeof(tune_share)) != 0))) {
		fprintf(stderr, "zytune: %s: not a tuning's file\n", path);
		close(fd);
		return NULL;
	}
	if (create) fchmod(fd, 0666);    /* every program that plays reads it, and leaves its meters */
	m = mmap(NULL, sizeof(tune_share), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	close(fd);
	if (m == MAP_FAILED) {
		fprintf(stderr, "zytune: %s: %s\n", path, strerror(errno));
		return NULL;
	}
	s = m;
	if (s->magic != TUNE_SHARE_MAGIC) {
		tune_params p;

		if (!create) {
			fprintf(stderr, "zytune: %s: not a tuning's file\n", path);
			return NULL;
		}
		memset(m, 0, sizeof(tune_share));
		tune_defaults(&p);
		tune_share_put(s, &p);
		s->in_db = s->out_db = -120.0f;
		TUNE_STORE(&s->magic, TUNE_SHARE_MAGIC);
	}
	return s;
}

static void say_params(const volatile tune_share *s)
{
	double n[TUNE_NUMS];
	tune_params p;
	uint32_t seen = 1;
	int i;

	if (!tune_share_read(s, &seen, &p)) {
		printf("E the settings are being written\n");
		return;
	}
	tune_to_nums(&p, n);
	printf("P");
	for (i = 0; i < TUNE_NUMS; i++) printf(" %.9g", n[i]);
	printf("\n");
}

/* TUNE_NUMS numbers from `argv`-like words into the file: 0, or -1 for a
 * count or a word that is not one */
static int put_nums(volatile tune_share *s, char **w, int count)
{
	double n[TUNE_NUMS];
	tune_params p;
	int i;

	if (count != TUNE_NUMS) return -1;
	for (i = 0; i < TUNE_NUMS; i++) {
		char *end;

		n[i] = strtod(w[i], &end);
		if (end == w[i] || *end) return -1;
	}
	tune_from_nums(&p, n);
	tune_clean(&p, 48000);
	tune_share_put(s, &p);
	return 0;
}

static void take_line(volatile tune_share *s, char *line, int *quit)
{
	char *w[TUNE_NUMS + 2], *tok, *save = NULL;
	int n = 0;

	for (tok = strtok_r(line, " \t\r", &save); tok && n < TUNE_NUMS + 2; tok = strtok_r(NULL, " \t\r", &save))
		w[n++] = tok;
	if (!n) return;
	if (!strcmp(w[0], "Q")) {
		*quit = 1;
	} else if (!strcmp(w[0], "G")) {
		say_params(s);
	} else if (!strcmp(w[0], "P")) {
		if (put_nums(s, w + 1, n - 1) != 0) printf("E P takes %d numbers\n", TUNE_NUMS);
	} else {
		printf("E no such line\n");
	}
}

static long long now_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

/* The meters said, then let down for the next look */
static void say_meters(volatile tune_share *s)
{
	const float in = s->in_db, out = s->out_db, gr = s->gr_db, lim = s->lim_db;

	printf("M %u %u %.1f %.1f %.2f %.2f %d\n", (unsigned)s->beat, (unsigned)s->rate,
	       (double)in, (double)out, (double)gr, (double)lim, s->hold != 0);
	s->in_db = in - 1.5f > -120.0f ? in - 1.5f : -120.0f;
	s->out_db = out - 1.5f > -120.0f ? out - 1.5f : -120.0f;
	s->gr_db = gr - 1.0f > 0.0f ? gr - 1.0f : 0.0f;
	s->lim_db = lim - 1.0f > 0.0f ? lim - 1.0f : 0.0f;
}

static int serve(void)
{
	volatile tune_share *s = share_open(1);
	char buf[4096];
	size_t len = 0;
	long long next;
	int quit = 0;

	if (!s) return 1;
	setvbuf(stdout, NULL, _IOLBF, 0);
	printf("H zytune 1 %s\n", share_path());
	say_params(s);
	next = now_ms() + TICK_MS;
	while (!quit) {
		struct pollfd pf = { 0, POLLIN, 0 };
		long long left = next - now_ms();
		int r;

		if (left <= 0) {
			say_meters(s);
			next += TICK_MS;
			if (next < now_ms()) next = now_ms() + TICK_MS;
			continue;
		}
		r = poll(&pf, 1, (int)left);
		if (r < 0 && errno != EINTR) break;
		if (r <= 0) continue;
		if (pf.revents & POLLIN) {
			ssize_t got = read(0, buf + len, sizeof buf - 1 - len);
			char *nl;

			if (got <= 0) break;
			len += (size_t)got;
			buf[len] = '\0';
			while ((nl = memchr(buf, '\n', len))) {
				*nl = '\0';
				take_line(s, buf, &quit);
				len -= (size_t)(nl + 1 - buf);
				memmove(buf, nl + 1, len);
			}
			if (len >= sizeof buf - 1) len = 0;     /* a line too long is no line */
		} else if (pf.revents & (POLLHUP | POLLERR | POLLNVAL)) {
			break;
		}
	}
	return 0;
}

/* A profile's file into the settings, the chain on */
static int load(const char *path)
{
	char text[TUNE_PROFILE_MAX], why[160], name[TUNE_PROFILE_NAME];
	volatile tune_share *s;
	tune_params p;
	size_t len;
	FILE *f = fopen(path, "r");

	if (!f) {
		fprintf(stderr, "zytune: %s: %s\n", path, strerror(errno));
		return 1;
	}
	len = fread(text, 1, sizeof text, f);
	fclose(f);
	if (len >= sizeof text) {
		fprintf(stderr, "zytune: %s: too long for a profile\n", path);
		return 2;
	}
	text[len] = '\0';
	if (memchr(text, '\0', len)) {
		fprintf(stderr, "zytune: %s: not text\n", path);
		return 2;
	}
	if (tune_profile_parse(text, &p, name, why, sizeof why) != 0) {
		fprintf(stderr, "zytune: %s: %s\n", path, why);
		return 2;
	}
	tune_clean(&p, 48000);
	if (!(s = share_open(1))) return 1;
	tune_share_put(s, &p);
	printf("zytune: %s%s%s\n", *name ? name : "a profile", *name ? ", from " : " from ", path);
	return 0;
}

static int profile(const char *name)
{
	char text[TUNE_PROFILE_MAX];
	volatile tune_share *s = share_open(0);
	tune_params p;
	uint32_t seen = 1;

	if (!s) return 1;
	if (!tune_share_read(s, &seen, &p) || !tune_profile_print(&p, name, text, sizeof text)) {
		fprintf(stderr, "zytune: the settings could not be read\n");
		return 1;
	}
	fputs(text, stdout);
	return 0;
}

/* The input device with the headphone switch, open: its fd, or -1 */
static int jack_open(void)
{
	DIR *d = opendir("/dev/input");
	struct dirent *e;
	int fd = -1;

	if (!d) return -1;
	while (fd < 0 && (e = readdir(d))) {
		unsigned long sw[(SW_MAX + 8 * sizeof(long)) / (8 * sizeof(long))];
		char path[280];

		if (strncmp(e->d_name, "event", 5)) continue;
		snprintf(path, sizeof path, "/dev/input/%s", e->d_name);
		if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0) continue;
		memset(sw, 0, sizeof sw);
		if (ioctl(fd, EVIOCGBIT(EV_SW, sizeof sw), sw) < 0 ||
		    !(sw[SW_HEADPHONE_INSERT / (8 * sizeof(long))] >> (SW_HEADPHONE_INSERT % (8 * sizeof(long))) & 1)) {
			close(fd);
			fd = -1;
		}
	}
	closedir(d);
	return fd;
}

static int watch(void)
{
	volatile tune_share *s = share_open(1);
	unsigned long sw[(SW_MAX + 8 * sizeof(long)) / (8 * sizeof(long))];
	struct input_event ev;
	int fd;

	if (!s) return 1;
	if ((fd = jack_open()) < 0) {
		TUNE_STORE(&s->hold, 0u);
		fprintf(stderr, "zytune: no input device has a headphone switch: nothing to watch\n");
		return 0;
	}
	memset(sw, 0, sizeof sw);
	if (ioctl(fd, EVIOCGSW(sizeof sw), sw) < 0) {
		fprintf(stderr, "zytune: the jack's state: %s\n", strerror(errno));
		return 1;
	}
	TUNE_STORE(&s->hold, (sw[SW_HEADPHONE_INSERT / (8 * sizeof(long))] >> (SW_HEADPHONE_INSERT % (8 * sizeof(long))) & 1) ? TUNE_HOLD_ALL : 0u);
	for (;;) {
		const ssize_t got = read(fd, &ev, sizeof ev);

		if (got < 0 && errno == EINTR) continue;
		if (got != (ssize_t)sizeof ev) {
			/* The device went: nothing says headphones are in any more */
			TUNE_STORE(&s->hold, 0u);
			fprintf(stderr, "zytune: the jack's input device ended\n");
			return 1;
		}
		if (ev.type == EV_SW && ev.code == SW_HEADPHONE_INSERT) TUNE_STORE(&s->hold, ev.value ? TUNE_HOLD_ALL : 0u);
	}
}

static int initns(char **argv)
{
	int fd = open("/proc/1/ns/mnt", O_RDONLY | O_CLOEXEC);

	if (fd < 0 || setns(fd, CLONE_NEWNS) != 0) {
		fprintf(stderr, "zytune: init's mount namespace: %s\n", strerror(errno));
		return 1;
	}
	close(fd);
	/* setns put the root and the working folder at the namespace's root */
	if (chdir("/") != 0) {
		fprintf(stderr, "zytune: /: %s\n", strerror(errno));
		return 1;
	}
	execvp(argv[0], argv);
	fprintf(stderr, "zytune: %s: %s\n", argv[0], strerror(errno));
	return 127;
}

int main(int argc, char **argv)
{
	volatile tune_share *s;

	if (argc >= 3 && !strcmp(argv[1], "initns")) return initns(argv + 2);
	if (argc == 2 && !strcmp(argv[1], "serve")) return serve();
	if (argc == 2 && !strcmp(argv[1], "watch")) return watch();
	if (argc == 3 && !strcmp(argv[1], "load")) return load(argv[2]);
	if (argc >= 2 && argc <= 3 && !strcmp(argv[1], "profile")) return profile(argc == 3 ? argv[2] : NULL);
	if (argc == 2 && (!strcmp(argv[1], "init") || !strcmp(argv[1], "show"))) {
		if (!(s = share_open(argv[1][0] == 'i'))) return 1;
		say_params(s);
		return 0;
	}
	if (argc >= 3 && !strcmp(argv[1], "set")) {
		if (!(s = share_open(1))) return 1;
		if (put_nums(s, argv + 2, argc - 2) != 0) {
			fprintf(stderr, "zytune: set takes %d numbers\n", TUNE_NUMS);
			return 2;
		}
		return 0;
	}
	fprintf(stderr, "usage: zytune init | show | set N1 ... N%d | load FILE | profile [NAME] | watch | serve | initns COMMAND [ARGS...]\n", TUNE_NUMS);
	return 2;
}
