/* SPDX-License-Identifier: GPL-3.0-only */
/* See src/spktune.h. */
#include "spktune.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "db.h"
#include "eqtune_follow.h"
#include "eqtune_profile.h"

/* Off is the only word kept: on is a new card's, no key (as the Equalizer's
 * Off is, src/eq.c) */
#define SPKTUNE_KEY "speaker.tune"

static tune_params          g_profile;
static char                 g_name[TUNE_PROFILE_NAME];
static bool                 g_here;
static bool                 g_on = true;
static volatile tune_share *g_share;
/* The hold last written. Never one this file writes at first, so the first
 * route is always said. */
static uint32_t             g_hold_said = TUNE_HOLD_ALL;

/* The profile into the shared file, `on` as the row is */
static void said(void)
{
	tune_params p = g_profile;

	if (!g_share) return;
	p.on = g_on;
	tune_share_put(g_share, &p);
}

void spktune_init(const char *root, const char *id)
{
	char path[512], why[96], v[8];
	static char text[TUNE_PROFILE_MAX];
	size_t n;
	FILE *f;
	int line;

	g_here = false;
	g_name[0] = '\0';
	if (!root || !id || !*id) return;
	snprintf(path, sizeof path, "%s/res/speaker/%s.tune", root, id);
	f = fopen(path, "rb");
	if (!f) {
		/* None made for this handheld: the usual case, said by no line */
		if (errno != ENOENT) fprintf(stderr, "speaker: %s: %s\n", path, strerror(errno));
		return;
	}
	n = fread(text, 1, sizeof text, f);
	fclose(f);
	if (n >= sizeof text) {
		fprintf(stderr, "speaker: %s is longer than a profile is (%d bytes)\n", path, TUNE_PROFILE_MAX);
		return;
	}
	text[n] = '\0';
	line = tune_profile_parse(text, &g_profile, g_name, why, sizeof why);
	if (line) {
		fprintf(stderr, "speaker: %s line %d: %s\n", path, line, why);
		return;
	}
	g_here = true;
	g_on = !(db_dev() && db_get_str(db_dev(), SPKTUNE_KEY, v, sizeof v, NULL) && !strcmp(v, "off"));
	g_share = tune_share_map(1, NULL);
	if (!g_share) fprintf(stderr, "speaker: %s: %s\n", tune_share_path(), strerror(errno));
	said();
	fprintf(stderr, "speaker: tuned for %s, %s\n", g_name[0] ? g_name : id, g_on ? "on" : "off");
}

bool spktune_here(void) { return g_here; }
const char *spktune_name(void) { return g_name; }
bool spktune_on(void) { return g_here && g_on; }

void spktune_set(bool on)
{
	if (!g_here || on == g_on) return;
	g_on = on;
	if (db_dev()) {
		if (on) db_del(db_dev(), SPKTUNE_KEY);
		else    db_set_str(db_dev(), SPKTUNE_KEY, "off");
	}
	said();
}

void spktune_route(bool games, bool mp4, bool music)
{
	const uint32_t h = (games ? 0u : TUNE_HOLD_GAMES) | (mp4 ? 0u : TUNE_HOLD_MP4) |
	                   (music ? 0u : TUNE_HOLD_MUSIC);

	if (!g_share || h == g_hold_said) return;
	TUNE_STORE(&g_share->hold, h);
	g_hold_said = h;
}
