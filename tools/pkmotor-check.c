/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-pkmotor: a port's rumble on a plain motor line (tools/pkmotor.h)
 * and the strength it goes on at (tools/pkcopy.h's pkcopy_share).
 *
 * The effects on a clock moved by hand: a play, its length, its end, a
 * delay, a repeat, a change while it plays, a stop, an erase, two at once,
 * every one stopped, a port that goes quiet, the clock's wrap; and a line
 * nobody asked for, which stays low and wakes nobody. Then, on Linux, the
 * helper itself on a file: started by the first play alone, high while it
 * plays, and low and gone when portkeys ends the pad, exits or is killed. */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "pkcopy.h"

static int fails, checks;

static void ck(int ok, const char *what)
{
	checks++;
	if (ok) return;
	fails++;
	printf("  FAIL %s\n", what);
}

static void up(pkm *k, int slot, unsigned strong, unsigned length, unsigned delay, unsigned now)
{
	pkm_take(k, &(pkm_order){ .op = PKM_UPLOAD, .slot = (uint8_t)slot, .strong = (uint16_t)strong,
	                          .length = (uint16_t)length, .delay = (uint16_t)delay }, now);
}
static void play(pkm *k, int slot, int count, unsigned now)
{
	pkm_take(k, &(pkm_order){ .op = PKM_PLAY, .slot = (uint8_t)slot, .count = count }, now);
}
static void op(pkm *k, int what, int slot, unsigned now)
{
	pkm_take(k, &(pkm_order){ .op = (uint8_t)what, .slot = (uint8_t)slot }, now);
}
/* Milliseconds high in [from, to), going by the wakes the helper would have:
 * at each it looks, and between them nothing may change */
static unsigned high(pkm *k, unsigned from, unsigned to)
{
	unsigned t = from, n = 0;

	while ((int)(to - t) > 0) {
		const bool on = pkm_pin(k, t);
		unsigned w = pkm_wake(k, t), left = to - t;

		if (w == 0) { ck(0, "a wake of 0 ms: the helper would spin"); return n; }
		if (w > left) w = left;
		if (on) n += w;
		t += w;
	}
	return n;
}

static void effects(unsigned t)
{
	pkm k;

	pkm_init(&k);
	ck(!pkm_pin(&k, t) && pkm_wake(&k, t) == BM_NEVER, "a line nobody asked for: low, and no wake");
	up(&k, 0, 0xFFFF, 64, 0, t);
	ck(!pkm_pin(&k, t) && pkm_wake(&k, t) == BM_NEVER, "an upload alone plays nothing");
	play(&k, 0, 1, t);
	ck(high(&k, t, t + 500) == 64, "Apotris's buzz: 64 ms at full strength, high for 64 ms, then low");
	ck(pkm_wake(&k, t + 500) == BM_NEVER, "and no wake after it");
	up(&k, 0, 0xFFFF, 64, 0, t + 500);
	ck(!pkm_pin(&k, t + 500), "an effect changed after its end does not play");

	pkm_init(&k); up(&k, 0, 0x8000, 0, 0, t); play(&k, 0, 1, t);
	ck(high(&k, t, t + 1000) == 500, "half strength: the line high half the time, as brick_motor.h has it");
	play(&k, 0, 0, t + 1000);
	ck(high(&k, t + 1000, t + 1500) == 0 && pkm_wake(&k, t + 1500) == BM_NEVER, "stopped: low at once");

	pkm_init(&k); up(&k, 0, 0xFFFF, 0xFFFF, 0, t); play(&k, 0, 1, t);
	up(&k, 0, 0, 0xFFFF, 0, t + 100); play(&k, 0, 1, t + 100);
	ck(high(&k, t + 100, t + 9000) == 0, "SDL's stop, the effect at strength 0 played again: low");

	pkm_init(&k); up(&k, 0, 0xFFFF, 100, 50, t); play(&k, 0, 2, t);
	ck(high(&k, t, t + 50) == 0 && high(&k, t + 50, t + 150) == 100 && high(&k, t + 150, t + 200) == 0 &&
	   high(&k, t + 200, t + 300) == 100 && high(&k, t + 300, t + 900) == 0, "a delay, and two plays of it");

	pkm_init(&k); up(&k, 0, 0xFFFF, 100, 0, t); play(&k, 0, 1, t);
	up(&k, 0, 0xFFFF, 100, 0, t + 80);
	ck(high(&k, t + 80, t + 500) == 100, "changed while it plays: its length from there");

	pkm_init(&k); up(&k, 0, 0xFFFF, 0, 0, t); up(&k, 1, 0xFFFF, 100, 0, t); play(&k, 0, 1, t); play(&k, 1, 1, t);
	op(&k, PKM_ERASE, 0, t + 50);
	ck(high(&k, t + 50, t + 500) == 50, "one of two erased, as a port's end erases them: the other to its end");
	op(&k, PKM_ERASE, 1, t + 500); play(&k, 1, 1, t + 500);
	ck(high(&k, t + 500, t + 900) == 0, "an erased effect played is nothing");

	pkm_init(&k); up(&k, 0, 0xFFFF, 0, 0, t); up(&k, 5, 0xFFFF, 0, 0, t); play(&k, 0, 1, t); play(&k, 5, 1, t);
	op(&k, PKM_HUSH, 0, t + 10);
	ck(high(&k, t + 10, t + 9000) == 0, "every one stopped (the in-game menu): low, and it stays");

	pkm_init(&k); up(&k, 0, 0xFFFF, 0, 0, t); play(&k, 0, 1, t);
	ck(high(&k, t, t + 20000) == BM_QUIET_MS, "a port that says no more: off after BM_QUIET_MS, as a Diatom game");
	play(&k, 0, 1, t + 20000);
	ck(pkm_pin(&k, t + 20000), "and on again at its next word");

	pkm_init(&k); up(&k, 200, 0xFFFF, 0, 0, t); play(&k, 200, 1, t);
	ck(!pkm_pin(&k, t), "an effect past the last is none");
}

static void share(void)
{
	ck(pkcopy_share(0xFFFF, 100, 0xFFFF) == 0xFFFF && pkcopy_share(0x1234, 100, 0xFFFF) == 0x1234,
	   "Rumble Full: what the port asked");
	ck(pkcopy_share(0xFFFF, 0, 0xFFFF) == 0 && pkcopy_share(1, 0, 0xFFFF) == 0, "Rumble Off: none");
	ck(pkcopy_share(0xFFFF, 35, 0xFFFF) == 22937 && pkcopy_share(0xFFFF, 65, 0xFFFF) == 42598,
	   "Low 35%, Medium 65%, rounded");
	ck(pkcopy_share(0xFFFF, 100, 0x8000) == 0x8000 && pkcopy_share(0xFFFF, 50, 0) == 0, "times the port's own gain");
	ck(pkcopy_share(0xFFFF, 100, 0xFFFF) == 0xFFFF && pkcopy_share(0xFFFF, 200, 0xFFFF) == 0xFFFF, "never over all of it");
}

static void kernels(void)
{
	ck(!pkcopy_ff_safe("4.9.191+", false) && !pkcopy_ff_safe("4.13.0", false) && !pkcopy_ff_safe("3.10.65", false),
	   "a kernel before 4.14 that gives no sign: no rumble for the port");
	ck(pkcopy_ff_safe("4.9.191+", true), "ZyperOS's 4.9, which gives it: rumble");
	ck(pkcopy_ff_safe("4.14.0", false) && pkcopy_ff_safe("5.15.147", false) && pkcopy_ff_safe("7.1.2", false),
	   "4.14 and later need none");
	ck(!pkcopy_ff_safe("", false) && !pkcopy_ff_safe(NULL, false), "a kernel that does not say: none");
}

#ifdef __linux__
static char pin_path[] = "/tmp/pkmotor-check.XXXXXX";
static int  opens;
static int pin_open(void) { opens++; return open(pin_path, O_WRONLY | O_CLOEXEC); }
static const pkmotor_line LINE = { pin_open };

static char level(void)
{
	char c = '?';
	int fd = open(pin_path, O_RDONLY);

	if (fd >= 0) { if (read(fd, &c, 1) != 1) c = '?'; close(fd); }
	return c;
}
static void nap(int ms) { nanosleep(&(struct timespec){ ms / 1000, (ms % 1000) * 1000000L }, NULL); }
/* Until the line is at `want`, 2 s at most */
static bool comes(char want)
{
	for (int i = 0; i < 200; i++) { if (level() == want) return true; nap(10); }
	return false;
}
static void start(pkmotor *m)
{
	ck(pkmotor_starts(m), "the first play starts the helper");
	pkmotor_order(m, &(pkm_order){ .op = PKM_UPLOAD, .strong = 0xFFFF });
	pkmotor_order(m, &(pkm_order){ .op = PKM_PLAY, .count = 1 });
}

static void helper(void)
{
	pkmotor m;
	pid_t kid;
	int fd = mkstemp(pin_path), st;

	if (fd < 0 || write(fd, "0", 1) != 1) { ck(0, "a file for the line"); return; }
	close(fd);
	pkmotor_init(&m, NULL);
	ck(!pkmotor_starts(&m), "no line, no helper");
	pkmotor_init(&m, &LINE);
	pkmotor_order(&m, &(pkm_order){ .op = PKM_UPLOAD, .strong = 0xFFFF });
	ck(opens == 0 && m.to < 0, "a port that never plays opens no line and starts nothing");
	start(&m);
	ck(comes('1') && opens == 1, "it sets the line high");
	ck(!pkmotor_starts(&m), "one helper, not two");
	pkmotor_end(&m);
	ck(comes('0'), "the pad closed: low");
	/* portkeys gone in every way it can go, the motor on */
	for (int how = 0; how < 3; how++) {
		static const char *const WHAT[] = { "portkeys exits: low", "portkeys is killed (KILL): low",
			                            "a TERM for everyone, portkeys and the helper: low" };
		if ((kid = fork()) == 0) {
			pkmotor_init(&m, &LINE);
			setpgid(0, 0);
			start(&m);
			if (how == 0) { nap(150); _exit(0); }
			for (;;) nap(1000);
		}
		setpgid(kid, kid);
		ck(comes('1'), "high while it lives");
		if (how == 1) kill(kid, SIGKILL);
		if (how == 2) kill(-kid, SIGTERM);
		while (waitpid(kid, &st, 0) < 0 && errno == EINTR) ;
		ck(comes('0'), WHAT[how]);
		nap(60);
		ck(level() == '0', "and it stays low");
	}
	unlink(pin_path);
}
#endif

int main(void)
{
	effects(1000);
	effects(0u - 300u);     /* the clock wraps inside each case */
	share();
	kernels();
#ifdef __linux__
	helper();
#else
	printf("pkmotor: the helper's own part is Linux's, skipped here\n");
#endif
	if (fails) { printf("pkmotor: %d of %d FAILED\n", fails, checks); return 1; }
	printf("pkmotor: ok (%d checks)\n", checks);
	return 0;
}
