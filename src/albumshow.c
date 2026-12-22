/* SPDX-License-Identifier: GPL-3.0-only */
/* Album's slideshow as times and places. See src/albumshow.h. */
#include "albumshow.h"

#include "design.h"

#include <string.h>

void ashow_begin(ashow *s, int n, int at, unsigned now)
{
	memset(s, 0, sizeof *s);
	s->n = n;
	s->at = at < 0 || at >= n ? 0 : at;
	s->next = n > 1 ? (s->at + 1) % n : s->at;
	s->since = now;
}

bool ashow_step(ashow *s, unsigned now, bool ready, bool failed)
{
	if (s->next == s->at) return false;
	if (s->fading) {
		if (now - s->fade_at < DS_MS_SHOW_FADE) return false;
		s->fading = false;
		s->at = s->next;
		s->next = (s->at + 1) % s->n;
		s->since = now;
		return true;
	}
	if (failed) {
		/* Round to the one that is on: there is no other that reads */
		s->next = ++s->passed >= s->n - 1 ? s->at : (s->next + 1) % s->n;
		if (s->next == s->at && s->passed < s->n - 1) s->next = (s->next + 1) % s->n;
		return true;
	}
	if (!ready || now - s->since < DS_MS_HOLD_SHOW) return false;
	s->fading = true;
	s->fade_at = now;
	s->passed = 0;
	return false;
}

float ashow_part(const ashow *s, unsigned now)
{
	float t;

	if (!s->fading) return 0;
	t = (float)(now - s->fade_at) / (float)DS_MS_SHOW_FADE;
	return t > 1 ? 1 : t;
}
