/* The slot a GPU core's next frame is drawn into, from the roles the
 * mailbox's three hold (port/gles_state.h): front, on the panel; inflight,
 * being drawn to it; pending, published and waiting. The lowest slot with
 * no role; with all three taken, the pending one, whose frame is dropped
 * unseen for the newer (`*stolen` says so; -1 otherwise). The OpenGL ES path
 * (diatom_port_gpu_target) and the Vulkan one (diatom_port_gpu_slot) take
 * it the same way. Checked by test/mailbox_test.c. */
#ifndef DIATOM_MAILBOX_PICK_H
#define DIATOM_MAILBOX_PICK_H

#include <stdbool.h>

static inline int mailbox_pick(int front, int inflight, int pending, int *stolen)
{
	int i;

	*stolen = -1;
	for (i = 0; i < 3; i++)
		if (i != front && i != inflight && i != pending) return i;
	*stolen = pending;
	return pending;
}

/* The next frame waits until the thread has drawn the last one given to it
 * (gpu_take_slot, port/gles_gpu.h). Not a Vulkan core's in fast forward:
 * every frame it draws goes to the thread, which draws one a refresh, so the
 * wait would be the game's speed. LocoRoco 2 on the R36S reached 1.5x where
 * OpenGL ES gave 2.1x (2026-12-22). A newer frame replaces the waiting one. */
static inline bool mailbox_turn_wait(bool vk_fast, unsigned drawn, unsigned given)
{
	return !vk_fast && drawn != given;
}

#endif
