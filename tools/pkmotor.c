/* SPDX-License-Identifier: GPL-3.0-only */
/* A port's rumble on a plain motor line: see pkmotor.h. */
#include "pkmotor.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0          /* a computer's: the check does not send */
#endif

void pkm_init(pkm *k)
{
	memset(k, 0, sizeof *k);
	bm_init(&k->m);
}

/* `now` at or past `t`, on a clock that may wrap */
static bool past(unsigned now, unsigned t) { return (int)(now - t) >= 0; }

/* The effects as they are at `now`: those at their end played again or over */
static void settle(pkm *k, unsigned now)
{
	for (int i = 0; i < PKM_EFFECTS; i++)
		while (k->e[i].count > 0 && k->e[i].length && past(now, k->e[i].from + k->e[i].length)) {
			if (--k->e[i].count > 0) k->e[i].from += k->e[i].length + k->e[i].delay;
		}
}

/* What they add up to, told to the motor when it changes, or at a word from
 * the port (`said`): brick_motor.h stops a motor nobody speaks for */
static void sum(pkm *k, unsigned now, bool said)
{
	unsigned strong = 0, weak = 0;
	int duty;

	for (int i = 0; i < PKM_EFFECTS; i++)
		if (k->e[i].count > 0 && past(now, k->e[i].from)) {
			strong += k->e[i].strong;
			weak += k->e[i].weak;
		}
	duty = bm_duty((uint16_t)(strong > 0xFFFF ? 0xFFFF : strong), (uint16_t)(weak > 0xFFFF ? 0xFFFF : weak), 1.0f);
	if (duty != k->duty || said) bm_set(&k->m, duty, now);
	k->duty = duty;
}

void pkm_take(pkm *k, const pkm_order *o, unsigned now)
{
	settle(k, now);
	if (o->op == PKM_HUSH) {
		for (int i = 0; i < PKM_EFFECTS; i++) k->e[i].count = 0;
	} else if (o->slot < PKM_EFFECTS) {
		switch (o->op) {
		case PKM_UPLOAD:
			k->e[o->slot].strong = o->strong;
			k->e[o->slot].weak = o->weak;
			k->e[o->slot].length = o->length;
			k->e[o->slot].delay = o->delay;
			/* Changed while it plays: its time from now, as ff-memless has it */
			if (k->e[o->slot].count > 0) k->e[o->slot].from = now + o->delay;
			break;
		case PKM_PLAY:
			k->e[o->slot].count = o->count > 0 ? o->count : 0;
			k->e[o->slot].from = now + k->e[o->slot].delay;
			break;
		case PKM_ERASE:
			memset(&k->e[o->slot], 0, sizeof k->e[0]);
			break;
		}
	}
	sum(k, now, true);
}

bool pkm_pin(pkm *k, unsigned now)
{
	settle(k, now);
	sum(k, now, false);
	return bm_pin(&k->m, now);
}

unsigned pkm_wake(const pkm *k, unsigned now)
{
	unsigned w = bm_wake(&k->m, now);

	for (int i = 0; i < PKM_EFFECTS; i++) {
		unsigned t = k->e[i].from;

		if (k->e[i].count <= 0) continue;
		if (past(now, t)) {
			if (!k->e[i].length) continue;
			t += k->e[i].length;
		}
		if (t - now < w) w = t - now;
	}
	return w;
}

/* ---- the helper ------------------------------------------------------------ */

static unsigned ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (unsigned)((uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u);
}

/* The helper's life. Forked from a program with threads, it calls only what
 * may be called then, and never returns. */
static void helper(int pin, int from)
{
	static pkm k;
	bool high = false;

	/* Nothing ends it but its socket: a TERM meant for portkeys, or for
	 * every program at a power-off, would leave the line as it is */
	for (int s = 1; s < 32; s++) signal(s, SIG_IGN);
	/* And nothing of portkeys's stays open for it: the joypad it holds and
	 * the port's pad go with portkeys */
	for (int fd = 3; fd < 1024; fd++)
		if (fd != pin && fd != from) close(fd);
	pkm_init(&k);
	for (;;) {
		struct pollfd p = { from, POLLIN, 0 };
		const unsigned now = ms();
		const bool want = pkm_pin(&k, now);
		unsigned wake;
		pkm_order o;
		ssize_t r;

		if (want != high) {
			if (pwrite(pin, want ? "1" : "0", 1, 0) != 1) break;
			high = want;
		}
		wake = pkm_wake(&k, now);
		if (poll(&p, 1, wake == BM_NEVER ? -1 : (int)wake) <= 0) continue;
		if ((r = recv(from, &o, sizeof o, 0)) < 0 && errno == EINTR) continue;
		if (r <= 0) break;
		if (r == (ssize_t)sizeof o) pkm_take(&k, &o, ms());
	}
	if (pwrite(pin, "0", 1, 0) != 1) _exit(1);
	_exit(0);
}

void pkmotor_init(pkmotor *m, const pkmotor_line *line)
{
	m->line = line;
	m->pin = m->to = -1;
	m->none = !line;
}

bool pkmotor_starts(pkmotor *m)
{
	int s[2];
	pid_t kid;

	if (m->to >= 0 || m->none) return false;
	if (m->pin < 0 && (m->pin = m->line->open()) < 0) {
		m->none = true;
		return false;
	}
	/* Whole orders, and an end each side sees */
	if (socketpair(AF_UNIX, SOCK_SEQPACKET, 0, s) != 0) {
		fprintf(stderr, "portkeys: no rumble for the port: %s\n", strerror(errno));
		m->none = true;
		return false;
	}
	/* Twice, so it is init's to reap: portkeys waits for its own alone */
	kid = fork();
	if (kid == 0) {
		kid = fork();
		if (kid == 0) helper(m->pin, s[1]);
		_exit(kid < 0);
	}
	close(s[1]);
	if (kid > 0) {
		int st;

		while (waitpid(kid, &st, 0) < 0 && errno == EINTR) ;
	} else {
		fprintf(stderr, "portkeys: no rumble for the port: %s\n", strerror(errno));
		close(s[0]);
		m->none = true;
		return false;
	}
	fcntl(s[0], F_SETFD, FD_CLOEXEC);
	m->to = s[0];
	return true;
}

void pkmotor_order(pkmotor *m, const pkm_order *o)
{
	if (m->to < 0) return;
	if (send(m->to, o, sizeof *o, MSG_NOSIGNAL | MSG_DONTWAIT) == (ssize_t)sizeof *o) return;
	/* The helper gone, or not reading: the line is set low here, and the
	 * next play starts another */
	fprintf(stderr, "portkeys: the rumble's helper is gone (%s); the motor off\n", strerror(errno));
	pkmotor_end(m);
}

void pkmotor_end(pkmotor *m)
{
	if (m->to >= 0) close(m->to);
	m->to = -1;
	if (m->pin >= 0 && pwrite(m->pin, "0", 1, 0) != 1)
		fprintf(stderr, "portkeys: the motor's line would not go low: %s\n", strerror(errno));
}
