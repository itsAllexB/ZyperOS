/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_ALBUM_STATE_H
#define ZYPEROS_ALBUM_STATE_H

/* What Album's page and its viewer share (DESIGN.md 11.68): the card's
 * pictures as src/album.h read them, the ones in sight, where each sits
 * (src/albumgrid.h), and their textures. The page is src/album_screen.c's,
 * the viewer src/album_view.c's; nothing else includes this. */
#include "album.h"
#include "albumgrid.h"
#include "app.h"

#include <SDL.h>
#include <stdbool.h>

#define ALBUM_ALBUMS 256

enum { ALBUM_TAB_LIBRARY, ALBUM_TAB_ALBUMS, ALBUM_TABS };

/* A picture as a texture: asked of the art workers, then here or not */
typedef struct {
	SDL_Texture *t;
	int w, h;
	bool asked, failed;
} album_tex;

typedef struct album_state {
	app *a;
	alb_item *it;                 /* the card's pictures, the newest first */
	int n;
	alb_item *del;                /* Recently Deleted */
	int ndel;
	alb_album al[ALBUM_ALBUMS];
	char al_name[ALBUM_ALBUMS][128];
	int nal;

	int tab;                      /* ALBUM_TAB_* */
	int open;                     /* the album that is open: its place in al; -1 for none */
	/* What is in sight. Pictures: each a place in `it` (in `del` when
	 * list_del). The Albums tab: nothing here, the albums are al's. */
	int *list;
	int nlist;
	bool list_del;
	alb_layout lay;
	album_tex *tex;               /* one a cell of the layout */
	int ntex;
	int win_first, win_last;      /* the cells that had a texture's turn last frame */

	int cur;                      /* the focused cell */
	int top_from, top_to;         /* the scroll, gliding */
	unsigned top_at;
	float ring_from[4], ring_to[4];
	unsigned ring_at;
	int keep_cur[ALBUM_TABS], keep_top[ALBUM_TABS];   /* each tab's place while another is up */
	bool oldest;                  /* Sort By: Oldest First */
	/* The focused picture's words, made when the focus moves */
	int words_for;
	char name[192], facts[224];
	unsigned name_at;             /* when it took the focus: a long name's slide starts there */
} album_state;

/* The picture at place `i` of what is in sight */
static inline alb_item *album_at(const album_state *st, int i)
{
	return st->list_del ? &st->del[st->list[i]] : &st->it[st->list[i]];
}

/* Shared by the two screens (src/album_screen.c has them) */
void album_words(album_state *st, const alb_item *it, char *name, size_t nn, char *facts, size_t fn);
void album_path(const alb_item *it, char *out, size_t n);
/* The model read again and the list in sight made again, the focus kept on
 * place `cur` or the last one before it */
void album_reload(album_state *st, int cur);
/* A picture read now, on this thread, no larger than `max_side`: for a shot,
 * where no worker runs. NULL when it cannot be read. */
SDL_Texture *album_load_now(SDL_Renderer *r, const char *path, int max_side, int *w, int *h);

#endif
