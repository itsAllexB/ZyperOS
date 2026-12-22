/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_ALBUMKEYS_SCREEN_H
#define ZYPEROS_ALBUMKEYS_SCREEN_H

/* Album's Shortcuts page (DESIGN.md 11.68), from MENU on its page: a row a
 * shortcut (src/albumkeys.h), its button at its right. A on a row waits for
 * a button and puts the shortcut on it; one that another shortcut has asks
 * to trade the two, the cursor on Cancel. The last row puts them back as
 * they ship. As the Hotkeys list does it (src/hotkeys_screen.h). */
#include "albumkeys.h"
#include "app.h"

/* As the handheld keeps them */
void album_keys_load(abk_keys *k);
/* The page; each change is kept at once and is in *k */
void album_keys_screen(app *a, abk_keys *k);
/* For the shots: the list, or with `waiting` the wait for a button */
void album_keys_shot(app *a, bool waiting);

#endif
