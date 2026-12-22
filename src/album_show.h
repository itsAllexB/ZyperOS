/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_ALBUM_SHOW_H
#define ZYPEROS_ALBUM_SHOW_H

/* Album's slideshow (DESIGN.md 11.68), its times src/albumshow.h's: the
 * pictures of the list in sight one after another on the whole screen, each
 * fading into the next, its name and its day at the lower left. From START
 * in the viewer, from the page's menu and a picture's; and the screensaver's
 * own when MENU > Display > Screensaver Shows says Album. */
#include "album_state.h"
#include "texload.h"

/* The art workers' place for its pictures; idx the picture's in its list */
#define ALBUM_SHOW_SYS (-213)

/* From place `at` of the list in sight until a button is pressed; the place
 * it was on then, for the focus */
int album_show(album_state *st, int at);

/* A picture read for it (src/album_screen.c's album_put) */
void album_show_got(texload_got *g);

/* ---- the screensaver's (src/saver_screen.c) ------------------------------- */

/* Asks for the card's favorites, or every picture when there are none, in an
 * order of its own each time: WAIT while the card is read, called again on
 * the next pass; NONE for a card with no picture; READY, and it is on. */
typedef enum { ALBUM_SAVER_NONE, ALBUM_SAVER_WAIT, ALBUM_SAVER_READY } album_saver_is;
album_saver_is album_saver_begin(app *a);
/* One pass: true when a frame is due (a fade moves, or a picture came) */
bool album_saver_step(app *a, unsigned now);
void album_saver_draw(app *a, unsigned now);
void album_saver_end(void);

/* One frame for a host shot, half way from the first picture to the next
 * with `fade` */
void album_show_shot(album_state *st, bool fade);

#endif
