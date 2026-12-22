/* SPDX-License-Identifier: GPL-3.0-only */
/* A picture made small for Album. See src/albumfit.h. */
#include "albumfit.h"

SDL_Surface *albumfit_shrink(SDL_Surface *src, int max_side)
{
	SDL_Surface *in, *out;
	int w, h, nw, nh;

	if (!src) return NULL;
	w = src->w;
	h = src->h;
	if (max_side < 1 || (w <= max_side && h <= max_side)) return src;
	if (w >= h) {
		nw = max_side;
		nh = (int)((long)h * max_side / w);
	} else {
		nh = max_side;
		nw = (int)((long)w * max_side / h);
	}
	if (nw < 1) nw = 1;
	if (nh < 1) nh = 1;

	in = src->format->format == SDL_PIXELFORMAT_ARGB8888 ? src : SDL_ConvertSurfaceFormat(src, SDL_PIXELFORMAT_ARGB8888, 0);
	if (in != src) SDL_FreeSurface(src);
	if (!in) return NULL;
	out = SDL_CreateRGBSurfaceWithFormat(0, nw, nh, 32, SDL_PIXELFORMAT_ARGB8888);
	if (!out || SDL_LockSurface(in) != 0) {
		SDL_FreeSurface(out);
		SDL_FreeSurface(in);
		return NULL;
	}
	if (SDL_LockSurface(out) != 0) {
		SDL_UnlockSurface(in);
		SDL_FreeSurface(out);
		SDL_FreeSurface(in);
		return NULL;
	}
	/* Each new pixel is the mean of the block of old ones it covers */
	for (int y = 0; y < nh; y++) {
		int y0 = (int)((long)y * h / nh), y1 = (int)((long)(y + 1) * h / nh);
		Uint32 *dst = (Uint32 *)((Uint8 *)out->pixels + (size_t)y * out->pitch);

		if (y1 <= y0) y1 = y0 + 1;
		for (int x = 0; x < nw; x++) {
			int x0 = (int)((long)x * w / nw), x1 = (int)((long)(x + 1) * w / nw);
			Uint64 a = 0, r = 0, g = 0, b = 0;
			Uint32 n;

			if (x1 <= x0) x1 = x0 + 1;
			for (int sy = y0; sy < y1; sy++) {
				const Uint32 *s = (const Uint32 *)((const Uint8 *)in->pixels + (size_t)sy * in->pitch) + x0;

				for (int sx = x0; sx < x1; sx++, s++) {
					a += *s >> 24;
					r += (*s >> 16) & 255;
					g += (*s >> 8) & 255;
					b += *s & 255;
				}
			}
			n = (Uint32)((y1 - y0) * (x1 - x0));
			dst[x] = (Uint32)(a / n) << 24 | (Uint32)(r / n) << 16 | (Uint32)(g / n) << 8 | (Uint32)(b / n);
		}
	}
	SDL_UnlockSurface(out);
	SDL_UnlockSurface(in);
	SDL_FreeSurface(in);
	return out;
}
