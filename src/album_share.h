/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_ALBUM_SHARE_H
#define ZYPEROS_ALBUM_SHARE_H

/* Album's pictures for File Transfer's page (src/hare.h's hare_set_album,
 * DESIGN.md 11.15 and 11.68): a list of what Album lists, and a file of it
 * to send. Read only: the page looks and downloads, and what is deleted is
 * deleted in Album. No SDL and no app, so the page's checks serve it too
 * (tools/portal-serve.c).
 *
 * The card is read on a thread, since the server's routes are answered in
 * the screen's own loop and a card can have thousands: until it is read the
 * list is {"wait":true}, and the page asks again. */
#include "album.h"

#include <stddef.h>

/* The card and its systems' folders, copied; forgets what was read. */
void album_share_begin(const char *card, const alb_sys *sys, int nsys, int openbor);
void album_share_end(void);

/* hare_set_album's two. The list: {"items":[{"p":"Screenshots/SNES/...png",
 * "w":"2026-12-22 21:40","n":"Super Metroid (USA)"}]}, the newest first. */
char *album_share_list(size_t *len, char *why, size_t wn);
/* `rel` opened for reading, with no link followed: a path from the card's
 * root that Album could list, in one of its folders. -1 for any other. */
int album_share_open(const char *rel);
/* Whether `rel` is such a path, by its text alone */
bool album_share_ok(const char *rel);

#endif
