/* SPDX-License-Identifier: GPL-3.0-only */
/* Album's model. See src/album.h. */
#include "album.h"

#include "shotname.h"

#include <string.h>
#include <strings.h>

bool alb_listed(const char *name)
{
	static const char *const ends[] = { ".png", ".jpg", ".jpeg" };
	size_t n;

	if (!name || name[0] == '.' || !name[0]) return false;
	n = strlen(name);
	for (size_t i = 0; i < sizeof ends / sizeof *ends; i++) {
		size_t e = strlen(ends[i]);

		if (n > e && !strcasecmp(name + n - e, ends[i])) return true;
	}
	return false;
}

void alb_head_of(long when, long now, alb_head *out)
{
	long day = when / 86400, ago = shot_days_before(when, now);
	int ny, h, mi, s;

	shot_parts(when, &out->year, &out->mon, &out->day, &h, &mi, &s);
	shot_parts(now, &ny, &h, &mi, &s, &h, &mi);
	/* 2000-01-01, day 0, was a Saturday */
	out->wday = (int)((day + 6) % 7);
	if (ago <= 0) {
		out->kind = ALB_H_TODAY;
		out->key = 4000000;
	} else if (ago < ALB_HEAD_DAYS) {
		out->kind = ago == 1 ? ALB_H_YESTERDAY : ago < 7 ? ALB_H_WEEKDAY : ALB_H_DAY;
		out->key = 3000000 + day;
	} else if (out->year == ny) {
		out->kind = ALB_H_MONTH;
		out->key = 2000000 + out->year * 12L + out->mon;
	} else {
		out->kind = ALB_H_YEAR;
		out->key = 1000000 + out->year;
	}
}
