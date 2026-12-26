/* SPDX-License-Identifier: GPL-3.0-only */
/* The XMB's entry on the PSP shelf. See src/pspxmb.h. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "pspxmb.h"

bool xmb_file(const char *file)
{
	return file && !strcasecmp(file, XMB_FILE);
}

bool xmb_entry(const char *tag, const char *file)
{
	return tag && !strcmp(tag, XMB_TAG) && xmb_file(file);
}

bool xmb_listing_has(const game_list *l)
{
	int i;

	for (i = 0; i < l->count; i++)
		if (xmb_file(l->items[i].file)) return true;
	return false;
}

bool xmb_listing_add(game_list *l)
{
	game_entry *more;

	if (xmb_listing_has(l)) return true;
	more = realloc(l->items, (size_t)(l->count + 1) * sizeof *more);
	if (!more) return false;
	l->items = more;
	memmove(&more[1], &more[0], (size_t)l->count * sizeof *more);
	memset(&more[0], 0, sizeof *more);
	/* As lib_scan_listing makes an entry from a file: the name its stem, the
	 * title left for lib_scan_finish */
	snprintf(more[0].file, sizeof more[0].file, "%s", XMB_FILE);
	snprintf(more[0].name, sizeof more[0].name, "%s", XMB_NAME);
	more[0].added = LIB_ADDED_UNKNOWN;
	l->count++;
	l->scanned = true;
	return true;
}

void xmb_pin(game_entry *items, int n)
{
	game_entry e;
	int i;

	for (i = 0; i < n && !xmb_file(items[i].file); i++) {}
	if (i <= 0 || i >= n) return;
	e = items[i];
	memmove(&items[1], &items[0], (size_t)i * sizeof *items);
	items[0] = e;
}

bool xmb_program(const char *saves, char *out, size_t n)
{
	int k = snprintf(out, n, "%s/%s", saves, XMB_PROGRAM);

	return k > 0 && (size_t)k < n;
}
