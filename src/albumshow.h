/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_ALBUMSHOW_H
#define ZYPEROS_ALBUMSHOW_H

/* Album's slideshow as times and places (DESIGN.md 11.68): a picture stays
 * hold-show, then fades into the next in show-fade, round the list. The next
 * one is read while this one stays, and a picture is never left for one that
 * is not there yet; one that cannot be read is passed over. No SDL:
 * tools/album-check.c holds it. Times are milliseconds of any clock that
 * only goes up; it may wrap. */
#include <stdbool.h>

typedef struct {
	int n;
	int at;             /* the picture that is on */
	int next;           /* the one read for after it; `at` when there is no other */
	int passed;         /* pictures passed over since the last that came */
	unsigned since;     /* when `at` was whole on the screen */
	bool fading;
	unsigned fade_at;
} ashow;

void ashow_begin(ashow *s, int n, int at, unsigned now);

/* One frame. `ready`: `next` is read. `failed`: it cannot be. True when what
 * is on or what to read next changed, so the caller has its pictures follow
 * `at` and `next`. */
bool ashow_step(ashow *s, unsigned now, bool ready, bool failed);

/* How much of `next` is over `at`: 0 while it stays, to 1 */
float ashow_part(const ashow *s, unsigned now);

#endif
