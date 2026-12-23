/* SPDX-License-Identifier: GPL-3.0-only OR MPL-2.0 */
/* Vendored from ZyperOS src/eqtune_follow.h, which is where it is changed:
 * MP4, the menu music and Diatom follow the speaker's tuning the same way.
 * Copy it back here whole; tools/check-copies.py compares. */
#ifndef ZYPEROS_EQTUNE_FOLLOW_H
#define ZYPEROS_EQTUNE_FOLLOW_H

/* The speaker's tuning (eqtune.h) in a program that plays 16-bit sound: the
 * shared file mapped, its settings followed, and the chain run in place.
 *
 * The launcher makes the file from the handheld's profile (src/spktune.c)
 * and keeps two things in it current: whether the player has the tuning on
 * (the settings' `on`) and whose sound is not on the speaker now (`hold`, a
 * bit a program: TUNE_HOLD_*). A program opens a tune_follow with its own
 * bit when a stream starts, and calls tune_follow_ready then
 * tune_follow_s16 on every chunk, after eqdsp.h's equalizer: the tuning is
 * what the speaker gets, whatever the player's own equalizer made. Nothing
 * is said over a socket, so a program that starts late, or again, has what
 * the others have.
 *
 * A handheld with no profile has no file: the open finds none and every
 * chunk after costs one test. The file is looked for when a stream starts,
 * never from the thread that plays.
 *
 * POSIX (open, mmap): eqtune.h itself stays free of both. */

#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include "eqtune.h"

static inline const char *tune_share_path(void)
{
	const char *e = getenv("ZYPEROS_EQTUNE_FILE");

	return e && *e ? e : TUNE_SHARE_PATH;
}

/* The file mapped, or NULL. `create`: made, and its folder, when it is not
 * there, for the one that writes the settings; a file that is not a
 * tuning's yet starts bypassed. Else it is only looked for: `*writable`
 * says whether the meters can be left in it. */
static inline volatile tune_share *tune_share_map(int create, int *writable)
{
	const char *path = tune_share_path();
	volatile tune_share *s;
	struct stat st;
	int fd, rw = 1;
	void *m;

	if (create) {
		char dir[256];
		const char *slash = strrchr(path, '/');

		if (slash && slash != path && (size_t)(slash - path) < sizeof dir) {
			memcpy(dir, path, (size_t)(slash - path));
			dir[slash - path] = '\0';
			if (mkdir(dir, 0755) != 0 && errno != EEXIST) return NULL;
		}
		fd = open(path, O_RDWR | O_CLOEXEC | O_CREAT, 0666);
	} else {
		fd = open(path, O_RDWR | O_CLOEXEC);
		if (fd < 0) {
			rw = 0;
			fd = open(path, O_RDONLY | O_CLOEXEC);
		}
	}
	if (fd < 0) return NULL;
	if (fstat(fd, &st) != 0 || (st.st_size < (off_t)sizeof(tune_share) &&
	                            (!create || ftruncate(fd, sizeof(tune_share)) != 0))) {
		close(fd);
		return NULL;
	}
	if (create) fchmod(fd, 0666);    /* every program that plays leaves its meters */
	m = mmap(NULL, sizeof(tune_share), rw ? PROT_READ | PROT_WRITE : PROT_READ, MAP_SHARED, fd, 0);
	close(fd);
	if (m == MAP_FAILED) return NULL;
	s = m;
	if (s->magic != TUNE_SHARE_MAGIC) {
		tune_params p;

		if (!create) {
			munmap(m, sizeof(tune_share));
			return NULL;
		}
		memset(m, 0, sizeof(tune_share));
		tune_defaults(&p);
		tune_share_put(s, &p);
		s->in_db = s->out_db = -120.0f;
		TUNE_STORE(&s->magic, TUNE_SHARE_MAGIC);
	}
	if (writable) *writable = rw;
	return s;
}

typedef struct {
	tune_state           t;
	volatile tune_share *share;      /* NULL: no tuning on this handheld */
	int                  writable;   /* the meters go back */
	uint32_t             seen, held; /* tune_share_take's */
	uint32_t             mask;       /* this program's bit of the hold */
	float                buf[TUNE_SEG * 2];
} tune_follow;

/* A stream starting at `rate`: the file looked for, and the chain at its
 * settings with no move. `mask` is the program's TUNE_HOLD_ bit. Not for
 * the thread that plays; a follow open already is closed first. */
static inline void tune_follow_open(tune_follow *f, int rate, uint32_t mask)
{
	tune_params p;

	if (f->share) munmap((void *)f->share, sizeof(tune_share));
	memset(f, 0, sizeof *f);
	f->mask = mask;
	f->seen = 1;
	f->held = 2;
	tune_init(&f->t, rate, 32768.0f);
	f->share = tune_share_map(0, &f->writable);
	if (f->share && tune_share_take(f->share, &f->seen, &f->held, f->mask, &p)) tune_jump(&f->t, &p);
}

static inline void tune_follow_close(tune_follow *f)
{
	if (f->share) munmap((void *)f->share, sizeof(tune_share));
	f->share = NULL;
}

/* The settings taken when they changed: whether tune_follow_s16 would change
 * a sample. False, the chunk is the speaker's as it is, and a caller with a
 * buffer to copy into need not. */
static inline int tune_follow_ready(tune_follow *f)
{
	tune_params p;

	if (!f->share) return 0;
	if (tune_share_take(f->share, &f->seen, &f->held, f->mask, &p)) tune_set(&f->t, &p);
	return tune_active(&f->t);
}

/* `frames` interleaved stereo frames through the chain, in place */
static inline void tune_follow_s16(tune_follow *f, int16_t *pcm, int frames)
{
	int at = 0, i;

	while (at < frames) {
		const int n = frames - at < TUNE_SEG ? frames - at : TUNE_SEG;
		int16_t *s = pcm + at * 2;

		for (i = 0; i < n * 2; i++) f->buf[i] = (float)s[i];
		tune_run_f(&f->t, f->buf, n);
		for (i = 0; i < n * 2; i++) {
			const float v = f->buf[i];

			s[i] = v >= 32767.0f ? 32767 : v <= -32768.0f ? -32768 : (int16_t)lrintf(v);
		}
		at += n;
	}
	if (f->writable) tune_share_meter(f->share, &f->t);
}

#endif
