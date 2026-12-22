/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_ALBUM_READ_H
#define ZYPEROS_ALBUM_READ_H

/* The card's pictures read for Album off the frame (DESIGN.md 11.68): a
 * card can have thousands in Pictures/, each one's time asked of the card,
 * and 10,000 of them held the page's first frame 670 ms on the Pixel 2. So
 * the page opens at once and its pictures come when they are read.
 *
 * One read at a time, on a thread of its own: what 30 days have passed over
 * taken off the card (alb_purge), then the pictures (alb_scan), then
 * Recently Deleted's list. The page waits a moment for it before its first
 * frame, so on a card of a few hundred they are there from the start. */
#include "album.h"
#include "app.h"

typedef struct album_reader album_reader;

/* Starts it; NULL with no memory. Without a thread to be had it reads here. */
album_reader *album_read_start(app *a);
/* Whether it is done, waiting `ms` at most for that */
bool album_read_done(album_reader *r, unsigned ms);
/* What it read, the caller's to free, once it is done; the reader is gone
 * after. False for a card it could not read (no memory): none of either. */
bool album_read_take(album_reader *r, alb_item **it, int *n, alb_item **del, int *ndel);
/* Left before it was done: told to stop, and waited for */
void album_read_drop(album_reader *r);

/* How many pictures the card has that Album lists, and in *deleted how many
 * Recently Deleted holds: names alone, for the home's group
 * (src/shelfbuild.c) */
int album_count(app *a, int *deleted);

/* Album's pictures given to File Transfer's page (src/album_share.h), and
 * taken back as File Transfer closes */
void album_share_card(app *a, bool on);

/* Now, as src/shotname.h keeps a time */
long album_now(void);

#endif
