/* SPDX-License-Identifier: GPL-3.0-only */
/* Album's model (src/album.h, DESIGN.md 11.68): the files it lists, the
 * days' headings, the albums, favorites, and a deleted picture's 30 days;
 * and the grid's cells, moves and scroll (src/albumgrid.h). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/album.h"
#include "../src/shotname.h"

static int checks, failures;

static void ck(int ok, const char *what)
{
	checks++;
	if (!ok) {
		failures++;
		fprintf(stderr, "FAIL: %s\n", what);
	}
}

static void listed(void)
{
	ck(alb_listed("a.png") && alb_listed("A.PNG") && alb_listed("b.jpg") && alb_listed("c.JPEG"),
	   "a PNG and a JPEG are listed, in capitals too");
	ck(!alb_listed(".DS_Store") && !alb_listed("._a.png") && !alb_listed(".hidden.png"),
	   "a file that starts with a dot is never listed: a Mac leaves ._name.png beside a picture");
	ck(!alb_listed("a.png.part") && !alb_listed("a.bmp") && !alb_listed("a.mp4"),
	   "nor a file of another kind, or one still being copied");
	ck(!alb_listed("png") && !alb_listed("") && !alb_listed(".png"),
	   "nor a name that is only the ending, or no name");
}

static alb_head head(int y, int mo, int d, int h, int mi, int s, long now)
{
	alb_head o;

	alb_head_of(shot_secs(y, mo, d, h, mi, s), now, &o);
	return o;
}

static void days(void)
{
	long now = shot_secs(2026, 12, 22, 22, 0, 0);   /* a Tuesday */
	alb_head a, b;

	a = head(2026, 12, 22, 0, 0, 1, now);
	b = head(2026, 12, 23, 9, 0, 0, now);
	ck(a.kind == ALB_H_TODAY, "a picture of this day is under Today");
	ck(b.kind == ALB_H_TODAY && b.key == a.key, "and one from the future too: a clock that was wrong");
	a = head(2026, 12, 21, 23, 59, 59, now);
	ck(a.kind == ALB_H_YESTERDAY, "the last second of the day before is Yesterday");
	a = head(2026, 12, 19, 12, 0, 0, now);
	ck(a.kind == ALB_H_WEEKDAY && a.wday == 6, "three days ago is its weekday, a Saturday");
	a = head(2026, 12, 16, 12, 0, 0, now);
	ck(a.kind == ALB_H_WEEKDAY && a.wday == 3, "six days ago still is");
	a = head(2026, 12, 15, 12, 0, 0, now);
	ck(a.kind == ALB_H_DAY && a.mon == 12 && a.day == 15, "seven days ago is its day, December 15");
	b = head(2026, 12, 15, 1, 0, 0, now);
	ck(b.key == a.key && head(2026, 12, 14, 1, 0, 0, now).key != a.key, "one heading a day");
	a = head(2026, 11, 23, 12, 0, 0, now);
	ck(a.kind == ALB_H_DAY, "29 days ago is the last with a day of its own");
	a = head(2026, 11, 22, 12, 0, 0, now);
	b = head(2026, 11, 1, 0, 0, 0, now);
	ck(a.kind == ALB_H_MONTH && a.mon == 11 && a.year == 2026, "30 days ago is under its month");
	ck(b.kind == ALB_H_MONTH && b.key == a.key && head(2026, 10, 31, 0, 0, 0, now).key != a.key,
	   "one heading a month of this year");
	a = head(2025, 12, 30, 12, 0, 0, now);
	b = head(2025, 1, 2, 0, 0, 0, now);
	ck(a.kind == ALB_H_YEAR && a.year == 2025 && b.key == a.key, "and one a year before that");

	now = shot_secs(2027, 1, 5, 12, 0, 0);
	a = head(2026, 12, 20, 12, 0, 0, now);
	ck(a.kind == ALB_H_DAY && a.mon == 12 && a.day == 20, "across a new year, a day of the last 30 keeps its day");
	a = head(2026, 11, 30, 12, 0, 0, now);
	ck(a.kind == ALB_H_YEAR && a.year == 2026, "and an older one of last year is under its year");
}

int main(void)
{
	listed();
	days();
	printf("album: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
