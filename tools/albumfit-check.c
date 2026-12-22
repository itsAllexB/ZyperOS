/* SPDX-License-Identifier: GPL-3.0-only */
/* A picture made small for Album (src/albumfit.h): a large one comes back
 * no larger than the side asked, a small one as it is, never one of no
 * width. */
#include <stdio.h>

#include <SDL.h>

#include "../src/albumfit.h"

static int checks, failures;

static void ck(int ok, const char *what)
{
	checks++;
	if (!ok) {
		failures++;
		fprintf(stderr, "FAIL: %s\n", what);
	}
}

static SDL_Surface *make(int w, int h)
{
	return SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
}

int main(void)
{
	SDL_Surface *s, *o;

	s = make(4000, 3000);
	o = albumfit_shrink(s, 256);
	ck(o && o != s && o->w == 256 && o->h == 192, "a 12-megapixel photo comes back 256 x 192");
	SDL_FreeSurface(o);
	s = make(256, 224);
	o = albumfit_shrink(s, 256);
	ck(o == s, "a screenshot is left as it is");
	SDL_FreeSurface(o);
	s = make(10, 4000);
	o = albumfit_shrink(s, 256);
	ck(o && o->w == 1 && o->h == 256, "a sliver keeps one pixel of width");
	SDL_FreeSurface(o);
	ck(albumfit_shrink(NULL, 256) == NULL, "nothing in, nothing out");
	printf("albumfit: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
