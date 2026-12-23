/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_EQTUNE_PROFILE_H
#define ZYPEROS_EQTUNE_PROFILE_H

/* A speaker's tuning as a file a person can read, write and review: one
 * handheld's settings for eqtune.h's chain (docs/speaker-tuning.md says how
 * one is made). Text, a setting a line:
 *
 *   # anything after a # is a note
 *   profile 1
 *   name TrimUI Smart Pro
 *   trim -11
 *   eq on
 *   band loshelf 91 -18 1
 *   band peak 218 12.5 0.63
 *   comp on
 *   threshold -27.5
 *   ratio 1.6
 *   knee 24
 *   attack 0.6
 *   release 2000
 *   makeup 5
 *   detector peak
 *   mix 1
 *   limiter on
 *   ceiling -0.5
 *
 * `profile 1` is the first line that is not a note: the format's number.
 * `band KIND HZ DB Q` is one of the equalizer's bands, in the order they are
 * written, TUNE_BANDS at most; the kinds are tune_kind_name's. Every other
 * line is a word and its value, in eqtune.h's units. A setting the file does
 * not name keeps tune_defaults', so a profile of an equalizer alone is its
 * bands and nothing else.
 *
 * A file is taken whole or not at all: a word that is not one, a number out
 * of what the chain runs (tune_clean's ranges) or a ninth band is an error
 * that names its line, never a value quietly moved. What is turned on is the
 * chain itself: a profile is a tuning to run, and whether it runs is the
 * player's switch, not the file's.
 *
 * No allocation and no file reads: the text in, the settings out, so
 * tools/eqtune-check.c holds it to this without a handheld. */

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

#include "eqtune.h"

#define TUNE_PROFILE_FORMAT 1
#define TUNE_PROFILE_MAX    8192     /* a profile's text is under this, notes and all */
#define TUNE_PROFILE_NAME   64

static inline const char *tune_kind_name(int type)
{
	static const char *const n[TUNE_TYPES] = { "off", "peak", "loshelf", "hishelf", "hipass", "lopass", "notch" };

	return type >= 0 && type < TUNE_TYPES ? n[type] : "off";
}

static inline int tune_kind_of(const char *w)
{
	int t;

	for (t = 0; t < TUNE_TYPES; t++)
		if (!strcmp(w, tune_kind_name(t))) return t;
	return -1;
}

/* A whole number of the word, in lo..hi: 1 with it in `*v` */
static inline int tune_profile_num(const char *w, double lo, double hi, float *v)
{
	char *end;
	const double d = strtod(w, &end);

	if (end == w || *end || !(d == d) || d < lo || d > hi) return 0;
	*v = (float)d;
	return 1;
}

static inline int tune_profile_switch(const char *w, int32_t *v)
{
	if (!strcmp(w, "on")) *v = 1;
	else if (!strcmp(w, "off")) *v = 0;
	else return 0;
	return 1;
}

/* `text` (ended by a NUL) into `p` and the profile's name into `name` (of
 * TUNE_PROFILE_NAME, "" for none): 0, or the line that is wrong, with why in
 * `why`. `p` is written only when the whole file is good. */
static inline int tune_profile_parse(const char *text, tune_params *p, char *name, char *why, size_t cap)
{
	/* a word, the field it sets, and what the chain runs (tune_clean) */
	const struct { const char *word; size_t at; double lo, hi; } nums[] = {
		{ "trim",      offsetof(tune_params, pre_db),     -24.0, 24.0 },
		{ "threshold", offsetof(tune_params, thresh_db),  -60.0, 0.0 },
		{ "ratio",     offsetof(tune_params, ratio),      1.0, 20.0 },
		{ "knee",      offsetof(tune_params, knee_db),    0.0, 24.0 },
		{ "attack",    offsetof(tune_params, attack_ms),  0.1, 200.0 },
		{ "release",   offsetof(tune_params, release_ms), 5.0, 2000.0 },
		{ "makeup",    offsetof(tune_params, makeup_db),  -12.0, 24.0 },
		{ "mix",       offsetof(tune_params, mix),        0.0, 1.0 },
		{ "ceiling",   offsetof(tune_params, ceil_db),    -12.0, 0.0 },
	};
	const struct { const char *word; size_t at; } switches[] = {
		{ "eq",      offsetof(tune_params, eq_on) },
		{ "comp",    offsetof(tune_params, comp_on) },
		{ "limiter", offsetof(tune_params, lim_on) },
	};
	tune_params got;
	char line[256], said[TUNE_PROFILE_NAME] = "";
	const char *at = text;
	int n = 0, bands = 0, headed = 0;
	size_t i;

	tune_defaults(&got);
	got.on = 1;
	while (*at) {
		const char *nl = strchr(at, '\n');
		const size_t len = nl ? (size_t)(nl - at) : strlen(at);
		char *w[6], *hash, *c;
		int words = 0;

		n++;
		if (len >= sizeof line) {
			snprintf(why, cap, "line %d is too long", n);
			return n;
		}
		memcpy(line, at, len);
		line[len] = '\0';
		at = nl ? nl + 1 : at + len;
		if ((hash = strchr(line, '#'))) *hash = '\0';
		/* The name is the rest of its line, spaces and all */
		for (c = line; *c == ' ' || *c == '\t'; c++) { }
		if (!strncmp(c, "name", 4) && (c[4] == ' ' || c[4] == '\t') && headed) {
			size_t l;

			for (c += 5; *c == ' ' || *c == '\t'; c++) { }
			l = strlen(c);
			while (l && (c[l - 1] == ' ' || c[l - 1] == '\t' || c[l - 1] == '\r')) l--;
			if (!l || l >= sizeof said) {
				snprintf(why, cap, "line %d: a name is 1 to %d letters", n, TUNE_PROFILE_NAME - 1);
				return n;
			}
			memcpy(said, c, l);
			said[l] = '\0';
			continue;
		}
		/* Its words, split in place: no strtok, which keeps its place in one
		 * spot for the whole program */
		for (c = line; *c && words < 6;) {
			while (*c == ' ' || *c == '\t' || *c == '\r') c++;
			if (!*c) break;
			w[words++] = c;
			while (*c && *c != ' ' && *c != '\t' && *c != '\r') c++;
			if (*c) *c++ = '\0';
		}
		if (!words) continue;
		if (!headed) {
			if (words != 2 || strcmp(w[0], "profile") || strcmp(w[1], "1")) {
				snprintf(why, cap, "line %d: a profile starts with \"profile %d\"", n, TUNE_PROFILE_FORMAT);
				return n;
			}
			headed = 1;
			continue;
		}
		if (!strcmp(w[0], "band")) {
			tune_band *k = &got.band[bands < TUNE_BANDS ? bands : 0];
			const int kind = words == 5 ? tune_kind_of(w[1]) : -1;

			if (bands >= TUNE_BANDS) {
				snprintf(why, cap, "line %d: the chain has %d bands", n, TUNE_BANDS);
				return n;
			}
			if (kind < 0 || !tune_profile_num(w[2], 20.0, 20000.0, &k->freq) ||
			    !tune_profile_num(w[3], -18.0, 18.0, &k->gain) || !tune_profile_num(w[4], 0.1, 20.0, &k->q)) {
				snprintf(why, cap, "line %d: a band is KIND HZ DB Q: a kind, 20 to 20000, -18 to 18, 0.1 to 20", n);
				return n;
			}
			k->type = kind;
			bands++;
			continue;
		}
		if (words != 2) {
			snprintf(why, cap, "line %d: \"%s\" takes one value", n, w[0]);
			return n;
		}
		if (!strcmp(w[0], "detector")) {
			if (!strcmp(w[1], "peak")) got.rms = 0;
			else if (!strcmp(w[1], "rms")) got.rms = 1;
			else {
				snprintf(why, cap, "line %d: the detector is peak or rms", n);
				return n;
			}
			continue;
		}
		for (i = 0; i < sizeof switches / sizeof *switches; i++)
			if (!strcmp(w[0], switches[i].word)) break;
		if (i < sizeof switches / sizeof *switches) {
			if (!tune_profile_switch(w[1], (int32_t *)((char *)&got + switches[i].at))) {
				snprintf(why, cap, "line %d: \"%s\" is on or off", n, w[0]);
				return n;
			}
			continue;
		}
		for (i = 0; i < sizeof nums / sizeof *nums; i++)
			if (!strcmp(w[0], nums[i].word)) break;
		if (i == sizeof nums / sizeof *nums) {
			snprintf(why, cap, "line %d: \"%s\" is not a setting", n, w[0]);
			return n;
		}
		if (!tune_profile_num(w[1], nums[i].lo, nums[i].hi, (float *)((char *)&got + nums[i].at))) {
			snprintf(why, cap, "line %d: \"%s\" is a number from %g to %g", n, w[0], nums[i].lo, nums[i].hi);
			return n;
		}
	}
	if (!headed) {
		snprintf(why, cap, "no \"profile %d\" line: not a profile", TUNE_PROFILE_FORMAT);
		return n ? n : 1;
	}
	*p = got;
	if (name) memcpy(name, said, sizeof said);
	if (why && cap) why[0] = '\0';
	return 0;
}

/* The settings as a profile's text: what tune_profile_parse takes back as
 * the same settings. Bands that are off are left out, as the file's order is
 * all a band's place is. The length written, or 0 when `cap` is too small. */
static inline size_t tune_profile_print(const tune_params *p, const char *name, char *out, size_t cap)
{
	size_t at = 0;
	int b, r;

#define TUNE_SAY(...) do { \
	r = snprintf(out + at, cap - at, __VA_ARGS__); \
	if (r < 0 || (size_t)r >= cap - at) return 0; \
	at += (size_t)r; \
} while (0)
	if (!cap) return 0;
	TUNE_SAY("profile %d\n", TUNE_PROFILE_FORMAT);
	if (name && *name) TUNE_SAY("name %s\n", name);
	TUNE_SAY("trim %.7g\n", (double)p->pre_db);
	TUNE_SAY("eq %s\n", p->eq_on ? "on" : "off");
	for (b = 0; b < TUNE_BANDS; b++) {
		const tune_band *k = &p->band[b];

		if (k->type <= TUNE_OFF || k->type >= TUNE_TYPES) continue;
		TUNE_SAY("band %s %.7g %.7g %.7g\n", tune_kind_name(k->type), (double)k->freq, (double)k->gain, (double)k->q);
	}
	TUNE_SAY("comp %s\n", p->comp_on ? "on" : "off");
	TUNE_SAY("threshold %.7g\n", (double)p->thresh_db);
	TUNE_SAY("ratio %.7g\n", (double)p->ratio);
	TUNE_SAY("knee %.7g\n", (double)p->knee_db);
	TUNE_SAY("attack %.7g\n", (double)p->attack_ms);
	TUNE_SAY("release %.7g\n", (double)p->release_ms);
	TUNE_SAY("makeup %.7g\n", (double)p->makeup_db);
	TUNE_SAY("detector %s\n", p->rms ? "rms" : "peak");
	TUNE_SAY("mix %.7g\n", (double)p->mix);
	TUNE_SAY("limiter %s\n", p->lim_on ? "on" : "off");
	TUNE_SAY("ceiling %.7g\n", (double)p->ceil_db);
#undef TUNE_SAY
	return at;
}

#endif
