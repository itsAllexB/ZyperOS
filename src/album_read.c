/* SPDX-License-Identifier: GPL-3.0-only */
/* The card's pictures read off the frame. See src/album_read.h. */
#include "album_read.h"

#include "album_share.h"
#include "hare.h"

#include "clock.h"
#include "home.h"
#include "shotname.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

struct album_reader {
	SDL_Thread *t;
	SDL_sem *done;
	bool is_done;
	atomic_bool stop;
	/* What it needs of the app, copied: the shelves are the frame's */
	alb_sys *sys;
	char (*folder)[256];
	int nsys, openbor;
	bool clock_ok;
	long today;
	/* What it read */
	alb_item *it, *del;
	int n, ndel;
};

long album_now(void)
{
	time_t t = time(NULL);
	struct tm tm;
	long s;

	localtime_r(&t, &tm);
	s = shot_secs(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
	return s < 0 ? 0 : s;
}

/* Each system's folder its own: never a group's, never MP4's. False with no
 * memory. */
static bool systems(app *a, album_reader *r)
{
	int n = sys_kept(a);

	r->openbor = -1;
	r->nsys = 0;
	r->sys = calloc((size_t)(n > 0 ? n : 1), sizeof *r->sys);
	r->folder = calloc((size_t)(n > 0 ? n : 1), sizeof *r->folder);
	if (!r->sys || !r->folder) return false;
	for (int si = 0; si < n; si++) {
		const system_cfg *sc = &a->sys.systems[si];

		snprintf(r->folder[si], sizeof r->folder[si], "%s", a->view[si].owner || is_mp4(sc) ? "" : sc->folder);
		r->sys[si].folder = r->folder[si];
		if (!a->view[si].owner && !strcmp(sc->tag, "OPENBOR")) r->openbor = si;
	}
	r->nsys = n;
	return true;
}

static void reader_free(album_reader *r)
{
	if (r->done) SDL_DestroySemaphore(r->done);
	free(r->sys);
	free(r->folder);
	free(r->it);
	free(r->del);
	free(r);
}

static int run(void *ctx)
{
	album_reader *r = ctx;

	alb_purge(P_CARD, r->today, r->clock_ok);
	r->n = alb_scan(P_CARD, r->sys, r->nsys, r->openbor, &r->stop, &r->it);
	if (!atomic_load(&r->stop)) r->ndel = alb_deleted(P_CARD, r->today, &r->del);
	SDL_SemPost(r->done);
	return 0;
}

album_reader *album_read_start(app *a)
{
	album_reader *r = calloc(1, sizeof *r);

	if (!r) return NULL;
	atomic_init(&r->stop, false);
	r->today = album_now() / 86400;
	r->clock_ok = clock_is_set(time(NULL));
	if (!systems(a, r) || !(r->done = SDL_CreateSemaphore(0))) {
		reader_free(r);
		return NULL;
	}
	if (!(r->t = SDL_CreateThread(run, "zyperos-album", r))) run(r);
	return r;
}

bool album_read_done(album_reader *r, unsigned ms)
{
	if (!r->is_done) r->is_done = SDL_SemWaitTimeout(r->done, ms) == 0;
	return r->is_done;
}

bool album_read_take(album_reader *r, alb_item **it, int *n, alb_item **del, int *ndel)
{
	bool ok = r->n >= 0;

	if (r->t) SDL_WaitThread(r->t, NULL);
	*it = r->it;
	*n = ok ? r->n : 0;
	*del = r->del;
	*ndel = r->ndel > 0 ? r->ndel : 0;
	r->it = r->del = NULL;
	reader_free(r);
	return ok;
}

void album_read_drop(album_reader *r)
{
	atomic_store(&r->stop, true);
	if (r->t) SDL_WaitThread(r->t, NULL);
	reader_free(r);
}

void album_share_card(app *a, bool on)
{
	album_reader r;

	hare_set_album(NULL, NULL);
	album_share_end();
	if (!on) return;
	memset(&r, 0, sizeof r);
	if (systems(a, &r)) {
		album_share_begin(P_CARD, r.sys, r.nsys, r.openbor);
		hare_set_album(album_share_list, album_share_open);
	}
	free(r.sys);
	free(r.folder);
}

int album_count(app *a, int *deleted)
{
	album_reader r;
	alb_item *del = NULL;
	int n = 0, nd;

	memset(&r, 0, sizeof r);
	if (systems(a, &r)) n = alb_count(P_CARD, r.sys, r.nsys, r.openbor);
	free(r.sys);
	free(r.folder);
	nd = alb_deleted(P_CARD, album_now() / 86400, &del);
	free(del);
	*deleted = nd > 0 ? nd : 0;
	return n;
}
