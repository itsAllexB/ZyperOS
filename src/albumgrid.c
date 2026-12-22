/* SPDX-License-Identifier: GPL-3.0-only */
/* Album's grid as numbers. See src/albumgrid.h. */
#include "albumgrid.h"

#include "ds/layout.h"

#include <stdlib.h>
#include <string.h>

/* How many of about `aim` wide, `gap` apart, fill a canvas between its
 * sides, and how wide each then is */
static int cols_for(int canvas_w, int aim, int gap, int *w, int *x0)
{
	int room = canvas_w - 2 * DS_ALBUM_SIDE;
	int cols = (room + gap + (aim + gap) / 2) / (aim + gap);

	if (cols < 1) cols = 1;
	*w = (room - gap * (cols - 1)) / cols;
	*x0 = (canvas_w - (cols * *w + (cols - 1) * gap)) / 2;
	return cols;
}

int alb_zoom_tile(int zoom)
{
	static const int TILE[ALB_ZOOMS] = { DS_ALBUM_TILE_NEAR, DS_ALBUM_TILE, DS_ALBUM_TILE_FAR, DS_ALBUM_TILE_FARTHEST };

	return TILE[zoom < 0 ? 0 : zoom >= ALB_ZOOMS ? ALB_ZOOMS - 1 : zoom];
}

static bool lay_begin(alb_layout *out, int n, int canvas_h, bool albums)
{
	memset(out, 0, sizeof *out);
	out->albums = albums;
	out->view_h = canvas_h - DS_ALBUM_TOP - DS_ALBUM_FOOT_ROOM;
	if (n <= 0) return true;
	out->cell = calloc((size_t)n, sizeof *out->cell);
	out->head = calloc((size_t)n, sizeof *out->head);
	if (!out->cell || !out->head) {
		alb_lay_free(out);
		return false;
	}
	return true;
}

bool alb_lay_photos(const long *key, int n, bool flat, int tile, int canvas_w, int canvas_h, alb_layout *out)
{
	int w, x0, y = 0, col = 0, row = -1;

	if (!lay_begin(out, n, canvas_h, false)) return false;
	out->cols = cols_for(canvas_w, tile, DS_ALBUM_GAP, &w, &x0);
	if (n <= 0) return true;
	for (int i = 0; i < n; i++) {
		if (flat ? i == 0 : (i == 0 || key[i] != key[i - 1])) {
			if (i) y += w + DS_ALBUM_PART_GAP;
			if (flat) {
				y = DS_ALBUM_FLAT_TOP;
			} else {
				out->head[out->nhead++] = (alb_headpos){ y, i };
				y += DS_ALBUM_HEAD_H;
			}
			col = 0;
			row++;
		} else if (col == out->cols) {
			y += w + DS_ALBUM_GAP;
			col = 0;
			row++;
		}
		out->cell[i] = (alb_cell){ x0 + col * (w + DS_ALBUM_GAP), y, w, w, row, col };
		col++;
	}
	out->n = n;
	out->height = y + w + DS_ALBUM_FOOT;
	return true;
}

bool alb_lay_albums(int n, int canvas_w, int canvas_h, alb_layout *out)
{
	int w, x0, h, pitch;

	if (!lay_begin(out, n, canvas_h, true)) return false;
	out->cols = cols_for(canvas_w, DS_ALBUM_CARD_W, DS_ALBUM_CARD_GAP, &w, &x0);
	if (n <= 0) return true;
	h = w * DS_ALBUM_CARD_H / DS_ALBUM_CARD_W;
	pitch = h + DS_ALBUM_CARD_NAME;
	for (int i = 0; i < n; i++) {
		int c = i % out->cols, r = i / out->cols;

		out->cell[i] = (alb_cell){ x0 + c * (w + DS_ALBUM_CARD_GAP), DS_ALBUM_FLAT_TOP + r * pitch, w, h, r, c };
	}
	out->n = n;
	out->height = DS_ALBUM_FLAT_TOP + ((n + out->cols - 1) / out->cols) * pitch;
	return true;
}

void alb_lay_free(alb_layout *l)
{
	free(l->cell);
	free(l->head);
	memset(l, 0, sizeof *l);
}

int alb_move(const alb_layout *l, int cur, int dx, int dy)
{
	int row, col, j;

	if (cur < 0 || cur >= l->n) return -1;
	if (dx) return cur + dx >= 0 && cur + dx < l->n ? cur + dx : -1;
	if (!dy) return cur;
	row = l->cell[cur].row;
	col = l->cell[cur].col;
	if (dy > 0) {
		/* the first of the row under, then along it */
		for (j = cur + 1; j < l->n && l->cell[j].row == row; j++) ;
		if (j >= l->n) return -1;
		while (j + 1 < l->n && l->cell[j + 1].row == row + 1 && l->cell[j].col < col) j++;
		return j;
	}
	/* the last of the row over, then back along it */
	j = cur - col - 1;
	if (j < 0) return -1;
	return l->cell[j].col > col ? j - (l->cell[j].col - col) : j;
}

int alb_aim(const alb_layout *l, int cur, int top)
{
	int over = l->albums || !l->nhead ? DS_ALBUM_FLAT_TOP : DS_ALBUM_OVER;
	int under = l->albums ? DS_ALBUM_CARD_UNDER : DS_ALBUM_UNDER;
	int max = l->height - l->view_h;
	const alb_cell *c;

	if (cur < 0 || cur >= l->n) return 0;
	c = &l->cell[cur];
	if (c->y - over < top) top = c->y - over;
	if (c->y + c->h + under > top + l->view_h) top = c->y + c->h + under - l->view_h;
	if (top > max) top = max;
	return top < 0 ? 0 : top;
}

void alb_window(const alb_layout *l, int top, int *first, int *last)
{
	int lo = 0, hi = l->n, near = l->n ? l->cell[0].h : 0;

	*first = 0;
	*last = -1;
	if (!l->n) return;
	/* the cells' tops never go back, so the first near one is a search */
	while (lo < hi) {
		int mid = (lo + hi) / 2;

		if (l->cell[mid].y + l->cell[mid].h < top - near) lo = mid + 1;
		else hi = mid;
	}
	*first = lo;
	for (hi = lo; hi < l->n && l->cell[hi].y <= top + l->view_h + near; hi++) ;
	*last = hi - 1;
}

int alb_head_at(const alb_layout *l, int top)
{
	int at = -1;

	for (int i = 0; i < l->nhead && l->head[i].y + DS_ALBUM_PILL_AFTER <= top; i++) at = i;
	return at;
}

void alb_fit(int w, int h, int room_w, int room_h, bool whole, int *ow, int *oh)
{
	*ow = *oh = 0;
	if (w <= 0 || h <= 0 || room_w <= 0 || room_h <= 0) return;
	if (whole) {
		int k = room_w / w < room_h / h ? room_w / w : room_h / h;

		if (k >= 1) {
			*ow = w * k;
			*oh = h * k;
			return;
		}
	}
	if ((long)w * room_h >= (long)h * room_w) {
		*ow = room_w;
		*oh = (int)((long)h * room_w / w);
	} else {
		*oh = room_h;
		*ow = (int)((long)w * room_h / h);
	}
	if (*ow < 1) *ow = 1;
	if (*oh < 1) *oh = 1;
}

void alb_zoom_fit(int w, int h, int room_w, int room_h, bool whole, int step, int *ow, int *oh)
{
	alb_fit(w, h, room_w, room_h, whole, ow, oh);
	if (step < 1) step = 1;
	if (step > ALB_STEPS) step = ALB_STEPS;
	*ow *= step;
	*oh *= step;
}

int alb_pan_most(int size, int room)
{
	return size > room ? (size - room) / 2 : 0;
}
