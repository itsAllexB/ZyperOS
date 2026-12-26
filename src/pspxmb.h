/* SPDX-License-Identifier: GPL-3.0-only */
/* The XMB: the PSP's own menu, run by PPSSPP from the PSP firmware on the
 * card, as an entry of the PSP shelf's own.
 *
 * The firmware is Sony's, and ZyperOS ships, downloads and copies none of
 * it. PPSSPP 2.0 unpacks the updater a game's own disc carries
 * (PSP_GAME/SYSDIR/UPDATE) into its NAND folder the first time such a game
 * starts, Saves/PSP/NAND on the card, and runs the firmware's menu when it
 * is handed that NAND's flash0/vsh/module/vshmain.prx: the file PPSSPP's
 * own app starts for "Launch XMB", and the one it asks of a firmware before
 * it offers that (Core/Util/PSARUnpack.cpp, hasVsh).
 *
 * So the PSP shelf lists the XMB while that file is on the card, and
 * nothing without it. The entry is the shelf's own, first on it (pinned
 * whatever the sort), as Splore's is on the PICO-8 shelf (src/pico8.h): no
 * file in the shelf's folder, never a game to count, scrape or delete. Its
 * name is PPSSPP's for it. It has no art: its card is drawn as a game's
 * with none is.
 *
 * A starts PPSSPP with the firmware's file and names the shelf's folder as
 * where the core's own menu opens games from (Diatom's RUN browse=), which
 * is where PPSSPP's XMB lists disc images from: Game > Memory Stick then
 * shows the shelf's games, each with its disc's own icon, and starts one.
 * A game started there runs in the entry's session: it ends back in the
 * XMB, its play time is the entry's, and it has no resume point or save
 * state, which PPSSPP keeps none of in the XMB. A game started from the
 * shelf has them, as ever.
 *
 * Nothing here touches SDL or a device (tools/pspxmb-check.c). */
#ifndef ZYPEROS_PSPXMB_H
#define ZYPEROS_PSPXMB_H

#include <stdbool.h>
#include <stddef.h>

#include "library.h"

/* The PSP shelf's tag (config/systems.cfg) and the core that runs the XMB */
#define XMB_TAG  "PSP"
#define XMB_CORE "ppsspp"
/* The XMB's entry: a name no scan makes (its extension is no game's), added
 * to the shelf's listing as Splore's is to the PICO-8 shelf's */
#define XMB_FILE "XMB.xmb"
#define XMB_NAME "XMB"
/* The firmware's menu program, in the card's Saves folder: PPSSPP's memory
 * stick is that folder, its NAND the stick's PSP/NAND */
#define XMB_PROGRAM "PSP/NAND/flash0/vsh/module/vshmain.prx"

/* Whether `file` (a listing's file name) is the XMB's entry, and whether a
 * game `file` of the system `tag` is: the PSP shelf's alone */
bool xmb_file(const char *file);
bool xmb_entry(const char *tag, const char *file);
/* Whether a listing has the XMB's entry, and the entry added to one that
 * lacks it, first, so a sort that keeps it first (xmb_pin) finds it there.
 * False when it could not be. */
bool xmb_listing_has(const game_list *l);
bool xmb_listing_add(game_list *l);
/* The XMB's entry moved to the front of `n` sorted entries (a shelf's games,
 * after its folders), the rest in their order */
void xmb_pin(game_entry *items, int n);
/* The firmware's menu program under the saves folder `saves` (the card's
 * Saves), into `out`; false when it does not fit */
bool xmb_program(const char *saves, char *out, size_t n);

#endif
