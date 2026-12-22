/* The slot a GPU core's next frame is drawn into (port/mailbox_pick.h): one
 * that holds no role, the lowest; with all three taken, the pending one,
 * whose frame the newer one replaces. Never the one on the panel (front) or
 * the one being drawn to it (inflight). Offline: the header alone. */
#include <stdio.h>

#include "../port/mailbox_pick.h"
#include "../port/vk_turn.h"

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

	/* The next frame waits its turn, but not a Vulkan core's in fast forward:
	 * the thread draws one frame a refresh, which would be its speed */
	ck(mailbox_turn_wait(false, 3, 4), "at 1x the core waits for the last frame to be drawn");
	ck(!mailbox_turn_wait(false, 4, 4), "and goes on once it is");
	ck(!mailbox_turn_wait(true, 3, 4), "in fast forward it does not wait");

	/* A Vulkan core's frame goes to the panel's thread once it is drawn and
	 * the host has said how frames are shown (port/vk_turn.h) */
	{
		vk_turn t = VK_TURN_INIT;

		ck(!vk_turn_ready(&t, 1), "nothing drawn, nothing said: not shown");
		t.drawn_fd[1] = 7;
		ck(!vk_turn_ready(&t, 1), "drawn before the host said how: held");
		t.shown = true;
		ck(vk_turn_ready(&t, 1), "and shown once it has");
		ck(!vk_turn_ready(&t, -1), "no slot being drawn: nothing to show");
		vk_turn_stop(&t);
		ck(!vk_turn_ready(&t, 1), "a frame that comes after the host stopped is held");
		t.shown = true;
		ck(vk_turn_given(&t, 1) == 7, "the slot given again: its old frame's fd comes back to close");
		ck(!vk_turn_ready(&t, 1), "and the slot is not shown before it is drawn again");
	}

	printf("mailbox-test: %d passed, %d failed\n", g_pass, g_fail);
	return g_fail ? 1 : 0;
}
