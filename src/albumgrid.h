/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_ALBUMGRID_H
#define ZYPEROS_ALBUMGRID_H

/* Album's grid as numbers (DESIGN.md 11.68): where each picture and each
 * album sits on the canvas, where a press of the d-pad goes, how far the
 * grid has to scroll, and which cells are near the window. No SDL and no
 * file: src/album_screen.c draws from it, and tools/album-check.c holds it
 * (make check-album). Its sizes are src/ds/layout.h's DS_ALBUM_*.
 *
 * Everything is in the canvas's units, y from the top of the grid's own
 * content (0 is its first heading, or its first row's room), not of the
 * screen: the page draws a cell at DS_ALBUM_TOP + y - the scroll.
 *
 * The Library has five pictures in a row on a 1024-wide canvas, 174 units
 * each, 6 apart; zoomed in three, zoomed out seven, then ten. A wider canvas
 * has as many of about that size as fill it, and a taller one a taller
 * window. The albums are four in a row there, 206
 * by 154, 24 apart, each with the room of its name under it. */
#include <stdbool.h>

typedef struct { int x, y, w, h, row, col; } alb_cell;
/* A heading: its top, and the first picture under it */
typedef struct { int y, item; } alb_headpos;
typedef struct {
	alb_cell *cell;
	int n;
	alb_headpos *head;
	int nhead;
	int height;        /* of the whole content */
	int cols;
	int view_h;        /* the window's height on this canvas */
	bool albums;
} alb_layout;

/* The grid's zooms, the nearest first; each is also how its headings group
 * the days (src/album.h's alb_group, the same number). And about how wide a
 * picture is at one. */
#define ALB_ZOOMS 4
#define ALB_ZOOM_SHIPS 1
int alb_zoom_tile(int zoom);

/* The pictures: key[i] is picture i's heading (alb_head.key), a new heading
 * wherever it changes; `flat` for a grid with no headings at all (an
 * album's); `tile` about how wide each is (alb_zoom_tile). False with no
 * memory; `out` is then empty. */
bool alb_lay_photos(const long *key, int n, bool flat, int tile, int canvas_w, int canvas_h, alb_layout *out);
bool alb_lay_albums(int n, int canvas_w, int canvas_h, alb_layout *out);
void alb_lay_free(alb_layout *l);

/* Where a press goes from `cur`: dx -1 or 1 along the order (Right at a
 * row's end goes on to the next row), dy -1 or 1 to the row over or under,
 * in the same column or that row's last. -1 at an end. */
int alb_move(const alb_layout *l, int cur, int dx, int dy);
/* The scroll that has `cur` in sight, changed from `top` only as far as it
 * must be: a picture keeps the room of a heading over it and a little under
 * it, an album a little over it and the room of its name under it. */
int alb_aim(const alb_layout *l, int cur, int top);
/* The cells within a picture's height of the window at `top`: the first and
 * the last (last < first for none). These are the ones worth a texture. */
void alb_window(const alb_layout *l, int top, int *first, int *last);
/* The heading that has scrolled off the window's top at `top`, the one the
 * page keeps in sight as a pill; -1 for none */
int alb_head_at(const alb_layout *l, int top);

/* A picture of w x h in a room: with `whole`, at the largest whole number
 * of times its size that fits (a screenshot's pixels stay square and
 * sharp); otherwise, and when not even once fits, as large as fits at its
 * own shape. */
void alb_fit(int w, int h, int room_w, int room_h, bool whole, int *ow, int *oh);

/* The viewer's zoom: `step` times the size alb_fit gives, 1 the whole of it,
 * so a screenshot's pixels stay whole at every step */
#define ALB_STEPS 4
void alb_zoom_fit(int w, int h, int room_w, int room_h, bool whole, int step, int *ow, int *oh);
/* How far a side of `size` can move either way from its middle in a room,
 * its edge never coming inside the room's: 0 where it fits */
int alb_pan_most(int size, int room);

#endif
