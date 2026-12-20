/* The slot a GPU core's next frame is drawn into (port/mailbox_pick.h): one
 * that holds no role, the lowest; with all three taken, the pending one,
 * whose frame the newer one replaces. Never the one on the panel (front) or
 * the one being drawn to it (inflight). Offline: the header alone. */
#include <stdio.h>

#include "../port/mailbox_pick.h"

static int g_fail, g_pass;

static void ck(int cond, const char *what)
{
	if (cond) { g_pass++; return; }
	g_fail++;
	printf("  FAIL %s\n", what);
}

int main(void)
{
	int s = 99, f, i, p, slot, bad = 0;

	ck(mailbox_pick(-1, -1, -1, &s) == 0 && s == -1, "no roles: slot 0, nothing stolen");
	ck(mailbox_pick(0, -1, 1, &s) == 2 && s == -1, "front 0, pending 1: slot 2");
	ck(mailbox_pick(0, 1, 2, &s) == 2 && s == 2, "all three taken: the pending one, stolen");
	ck(mailbox_pick(2, 0, -1, &s) == 1 && s == -1, "front 2, inflight 0: slot 1");

	for (f = -1; f < 3; f++)
		for (i = -1; i < 3; i++)
			for (p = -1; p < 3; p++) {
				slot = mailbox_pick(f, i, p, &s);
				if (slot < 0 || slot > 2 || slot == f || slot == i) bad++;
			}
	ck(bad == 0, "of all 64 role mixes, never front or inflight");

	printf("mailbox-test: %d passed, %d failed\n", g_pass, g_fail);
	return g_fail ? 1 : 0;
}
