/* The slot a GPU core's next frame is drawn into, from the roles the
 * mailbox's three hold (port/gles_state.h): front, on the panel; inflight,
 * being drawn to it; pending, published and waiting. The lowest slot with
 * no role; with all three taken, the pending one, whose frame is dropped
 * unseen for the newer (`*stolen` says so; -1 otherwise). The OpenGL ES path
 * (diatom_port_gpu_target) and the Vulkan one (diatom_port_gpu_slot) take
 * it the same way. Checked by test/mailbox_test.c. */
#ifndef DIATOM_MAILBOX_PICK_H
#define DIATOM_MAILBOX_PICK_H

static inline int mailbox_pick(int front, int inflight, int pending, int *stolen)
{
	int i;

	*stolen = -1;
	for (i = 0; i < 3; i++)
		if (i != front && i != inflight && i != pending) return i;
	*stolen = pending;
	return pending;
}

#endif
