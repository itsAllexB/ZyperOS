/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_ALBUMFIT_H
#define ZYPEROS_ALBUMFIT_H

/* A picture made small for Album (DESIGN.md 11.68), on an art worker, never
 * on a frame: a screenshot is a few hundred pixels a side and is left as it
 * is, but a file of the player's own in Pictures/ can be a camera's twelve
 * megapixels, 48 MB as a texture, on a handheld whose screen is 640 wide.
 * The page asks for its tiles at 256 a side at most and the viewer at the
 * panel's longer side.
 *
 * Made smaller by the mean of the pixels each new one covers, so a photo is
 * smooth and not a sample of every fifteenth pixel. Never made larger: that
 * is the draw's, by the nearest pixel. Only SDL's surfaces, no renderer:
 * tools/albumfit-check.c holds it (make check-albumfit). */
#include <SDL.h>

/* `src` no larger than `max_side` on its longer side. A picture that
 * already is comes back as it is, the same surface. Otherwise a new ARGB8888
 * surface, `src` freed. NULL for NULL, and NULL (with `src` freed) when
 * there was no memory for the smaller one. */
SDL_Surface *albumfit_shrink(SDL_Surface *src, int max_side);

#endif
