/* SPDX-License-Identifier: GPL-3.0-only */
/* Album's group on the home. See src/shots_screen.h. */
#include "shots_screen.h"

#include "shelfbuild.h"

bool shots_shelf(app *a, int s)
{
	return s >= 0 && s == shelf_shots_at(a);
}

static bool g_taken;

void shots_taken(void)
{
	g_taken = true;
}

bool shots_take_new(void)
{
	bool was = g_taken;

	g_taken = false;
	return was;
}
