/* SPDX-License-Identifier: GPL-3.0-only */
/* The XMB's entry on the PSP shelf (src/pspxmb.c): which file name and
 * which shelf's it is, the entry added to a listing once and first, kept
 * first after a sort, and the firmware's menu program under the saves
 * folder. No SDL, no device, no file of Sony's: the launcher's half, on a
 * made-up card, is tools/pspxmb-check.py.
 *
 *     make check-pspxmb */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/pspxmb.h"

static int fails;

#define CHECK(cond, what) do { \
	if (cond) printf("  ok   %s\n", what); \
	else { printf("  FAIL %s\n", what); fails++; } } while (0)

int main(void)
{
	printf("the XMB's entry:\n");
	CHECK(xmb_file(XMB_FILE) && xmb_file("xmb.XMB") && !xmb_file("XMB.iso") && !xmb_file("XMB") &&
	      !xmb_file(NULL), "its file is its own name, in any case: a game named XMB is a game");
	CHECK(xmb_entry("PSP", XMB_FILE) && !xmb_entry("PS1", XMB_FILE) && !xmb_entry("PSP", "Lumines.iso") &&
	      !xmb_entry(NULL, XMB_FILE), "the PSP shelf's alone");
	{
		game_list l = { 0 };
		game_entry e[4];

		CHECK(!xmb_listing_has(&l) && xmb_listing_add(&l) && l.count == 1 && xmb_file(l.items[0].file) &&
		      !strcmp(l.items[0].name, "XMB") && l.items[0].added == LIB_ADDED_UNKNOWN && l.scanned,
		      "added to an empty listing, named XMB");
		CHECK(xmb_listing_add(&l) && l.count == 1 && xmb_listing_has(&l), "never twice");
		free(l.items);

		memset(&l, 0, sizeof l);
		l.items = calloc(2, sizeof *l.items);
		l.count = 2;
		snprintf(l.items[0].file, sizeof l.items[0].file, "%s", "Lumines.iso");
		snprintf(l.items[1].file, sizeof l.items[1].file, "%s", "Wipeout Pulse.cso");
		CHECK(xmb_listing_add(&l) && l.count == 3 && xmb_file(l.items[0].file) &&
		      !strcmp(l.items[1].file, "Lumines.iso") && !strcmp(l.items[2].file, "Wipeout Pulse.cso"),
		      "first in a listing with games, the games after it as they were");
		free(l.items);

		memset(e, 0, sizeof e);
		snprintf(e[0].file, sizeof e[0].file, "%s", "Lumines.iso");
		snprintf(e[1].file, sizeof e[1].file, "%s", "Wipeout Pulse.cso");
		snprintf(e[2].file, sizeof e[2].file, "%s", XMB_FILE);
		snprintf(e[3].file, sizeof e[3].file, "%s", "Zuma.iso");
		xmb_pin(e, 4);
		CHECK(xmb_file(e[0].file) && !strcmp(e[1].file, "Lumines.iso") &&
		      !strcmp(e[2].file, "Wipeout Pulse.cso") && !strcmp(e[3].file, "Zuma.iso"),
		      "first after a sort, the games in their order");
		xmb_pin(e + 1, 3);
		CHECK(!strcmp(e[1].file, "Lumines.iso") && !strcmp(e[3].file, "Zuma.iso"),
		      "a shelf without it is left as it is");
	}
	{
		char p[128], s[8];

		CHECK(xmb_program("/mnt/SDCARD/Saves", p, sizeof p) &&
		      !strcmp(p, "/mnt/SDCARD/Saves/PSP/NAND/flash0/vsh/module/vshmain.prx"),
		      "the firmware's menu program: PPSSPP's NAND under Saves, flash0/vsh/module/vshmain.prx");
		CHECK(!xmb_program("/mnt/SDCARD/Saves", s, sizeof s), "a path that does not fit is said");
	}
	if (fails) {
		printf("\n%d failed\n", fails);
		return 1;
	}
	printf("\nall passed\n");
	return 0;
}
