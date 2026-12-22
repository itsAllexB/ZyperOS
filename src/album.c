/* SPDX-License-Identifier: GPL-3.0-only */
/* Album's model. See src/album.h. */
#include "album.h"

#include "shotname.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>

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

/* ---- the scan ------------------------------------------------------------- */

typedef struct { alb_item *it; int n, cap; bool full; } alb_list;

static alb_item *list_add(alb_list *l)
{
	if (l->n == l->cap) {
		int cap = l->cap ? l->cap * 2 : 256;
		alb_item *g = realloc(l->it, (size_t)cap * sizeof *g);

		if (!g) { l->full = true; return NULL; }
		l->it = g;
		l->cap = cap;
	}
	memset(&l->it[l->n], 0, sizeof *l->it);
	return &l->it[l->n++];
}

/* A file's own time as shot_secs keeps one: its wall clock */
static long file_when(const char *path)
{
	struct stat st;
	struct tm tm;
	time_t t;
	long when;

	if (stat(path, &st) != 0) return -1;
	t = st.st_mtime;
	localtime_r(&t, &tm);
	when = shot_secs(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
	return when < 0 ? 0 : when;
}

/* One folder of shots, `rel` from the card's root */
static void scan_shots(const char *card, const char *rel, bool openbor, int owner, alb_list *l)
{
	char dir[1024], game[256], full[1536];
	struct dirent *e;
	DIR *d;

	snprintf(dir, sizeof dir, "%s/%s", card, rel);
	if (!(d = opendir(dir))) return;
	while (!l->full && (e = readdir(d))) {
		alb_item *it;
		long when = 0;

		if (e->d_name[0] == '.') continue;
		if (openbor) {
			if (!shot_parse_openbor(e->d_name, game, sizeof game, NULL)) continue;
			snprintf(full, sizeof full, "%s/%s", dir, e->d_name);
			if ((when = file_when(full)) < 0) continue;
		} else if (!shot_parse(e->d_name, game, sizeof game, &when)) {
			continue;
		}
		if (strlen(rel) + 1 + strlen(e->d_name) >= sizeof it->path) continue;
		if (!(it = list_add(l))) break;
		snprintf(it->path, sizeof it->path, "%s/%s", rel, e->d_name);
		it->when = when;
		it->owner = (short)owner;
		it->glen = (unsigned short)strlen(game);
		it->kind = ALB_SHOT;
	}
	closedir(d);
}

static void scan_pictures(const char *card, const char *rel, int depth, alb_list *l)
{
	char dir[1024], sub[512], full[1536];
	struct dirent *e;
	struct stat st;
	DIR *d;

	snprintf(dir, sizeof dir, "%s/%s", card, rel);
	if (!(d = opendir(dir))) return;
	while (!l->full && (e = readdir(d))) {
		alb_item *it;
		long when;

		if (e->d_name[0] == '.') continue;
		if (strlen(rel) + 1 + strlen(e->d_name) >= sizeof it->path) continue;
		snprintf(full, sizeof full, "%s/%s", dir, e->d_name);
		if (stat(full, &st) != 0) continue;
		if (S_ISDIR(st.st_mode)) {
			if (depth < ALB_PICTURES_DEPTH) {
				snprintf(sub, sizeof sub, "%s/%s", rel, e->d_name);
				scan_pictures(card, sub, depth + 1, l);
			}
			continue;
		}
		if (!S_ISREG(st.st_mode) || !alb_listed(e->d_name) || (when = file_when(full)) < 0) continue;
		if (!(it = list_add(l))) break;
		snprintf(it->path, sizeof it->path, "%s/%s", rel, e->d_name);
		it->when = when;
		it->owner = -1;
		it->kind = ALB_PIC;
	}
	closedir(d);
}

static int newest_first(const void *x, const void *y)
{
	const alb_item *a = x, *b = y;

	return a->when != b->when ? (a->when > b->when ? -1 : 1) : strcmp(a->path, b->path);
}

int alb_scan(const char *card, const alb_sys *sys, int nsys, int openbor, alb_item **out)
{
	alb_list l = { 0 };
	char rel[512];

	*out = NULL;
	for (int si = 0; si < nsys; si++) {
		int k;

		if (!sys[si].folder || !sys[si].folder[0]) continue;
		for (k = 0; k < si; k++)
			if (sys[k].folder && !strcmp(sys[k].folder, sys[si].folder)) break;
		if (k == si) {
			snprintf(rel, sizeof rel, "%s/%s", SHOT_DIR, sys[si].folder);
			scan_shots(card, rel, false, si, &l);
		}
		if (si == openbor) scan_shots(card, SHOT_OPENBOR_DIR, true, si, &l);
	}
	snprintf(rel, sizeof rel, "%s/%s", SHOT_DIR, SHOT_LAUNCHER_DIR);
	scan_shots(card, rel, false, -1, &l);
	scan_pictures(card, ALB_PICTURES_DIR, 1, &l);
	if (l.full) { free(l.it); return -1; }
	if (!l.n) { free(l.it); return 0; }
	qsort(l.it, (size_t)l.n, sizeof *l.it, newest_first);
	*out = l.it;
	return l.n;
}

/* ---- the albums ----------------------------------------------------------- */

const char *alb_base(const alb_item *it)
{
	const char *s = strrchr(it->path, '/');

	return s ? s + 1 : it->path;
}

static bool same_game(const alb_album *a, const alb_item *it)
{
	return it->kind == ALB_SHOT && it->owner == a->owner && it->glen && strlen(a->game) == it->glen &&
	       !memcmp(a->game, alb_base(it), it->glen);
}

bool alb_in_album(const alb_album *a, const alb_item *it)
{
	switch (a->kind) {
	case ALB_A_FAV: return it->fav && !it->days;
	case ALB_A_PICS: return it->kind == ALB_PIC && !it->days;
	case ALB_A_GAME: return same_game(a, it) && !it->days;
	case ALB_A_DELETED: return it->days > 0;
	}
	return false;
}

int alb_albums(const alb_item *it, int n, const alb_item *del, int ndel, alb_album *out, int cap)
{
	int na = 0, games;

	if (cap < 3) return 0;
	memset(out, 0, (size_t)cap * sizeof *out);
	out[na] = (alb_album){ .kind = ALB_A_FAV, .owner = -1, .first = -1 };
	out[na + 1] = (alb_album){ .kind = ALB_A_PICS, .owner = -1, .first = -1 };
	for (int i = 0; i < n; i++)
		for (int k = 0; k < 2; k++)
			if (alb_in_album(&out[na + k], &it[i])) {
				if (!out[na + k].count++) out[na + k].first = i;
			}
	na += 2;
	games = na;
	for (int i = 0; i < n; i++) {
		int k;

		if (it[i].kind != ALB_SHOT || !it[i].glen || it[i].glen >= sizeof out->game) continue;
		for (k = games; k < na; k++)
			if (same_game(&out[k], &it[i])) break;
		if (k == na) {
			if (na >= cap - 1) continue;   /* room for Recently Deleted, always */
			out[na] = (alb_album){ .kind = ALB_A_GAME, .owner = it[i].owner, .first = i };
			memcpy(out[na].game, alb_base(&it[i]), it[i].glen);
			na++;
		}
		out[k].count++;
	}
	out[na] = (alb_album){ .kind = ALB_A_DELETED, .owner = -1, .count = ndel, .first = ndel > 0 && del ? 0 : -1 };
	return na + 1;
}
