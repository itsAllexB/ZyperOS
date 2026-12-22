/* SPDX-License-Identifier: GPL-3.0-only */
/* Album's model. See src/album.h. */
#include "album.h"

#include <string.h>
#include <strings.h>

bool alb_listed(const char *name)
{
	static const char *const ends[] = { ".png", ".jpg", ".jpeg" };
	size_t n;

	if (!name || name[0] == '.' || !name[0]) return false;
	n = strlen(name);
	for (size_t i = 0; i < sizeof ends / sizeof *ends; i++) {
		size_t e = strlen(ends[i]);

		if (n > e && !strcasecmp(name + n - e, ends[i])) return true;
	}
	return false;
}
