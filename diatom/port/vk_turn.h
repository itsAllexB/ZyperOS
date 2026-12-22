/* When a Vulkan core's frame goes to the panel's thread (port/vk_gpu.h).
 * The core draws and presents on a thread of its own, a frame or two behind
 * its emulation, so its frame can come before the host has said how frames
 * are shown, or after the host stopped presenting (the menu opens, the
 * launcher takes the display). Such a frame is held in its slot: it goes at
 * the host's next word, or is dropped when the core draws into the slot
 * again. Every field under g_mx. Checked by test/mailbox_test.c. */
#ifndef DIATOM_VK_TURN_H
#define DIATOM_VK_TURN_H

#include <stdbool.h>

typedef struct {
	bool shown;          /* the host said how frames are shown, and has not stopped */
	int  drawn_fd[3];    /* each slot's frame is drawn once this sync file signals; -1 with none */
} vk_turn;

#define VK_TURN_INIT { false, { -1, -1, -1 } }

/* The frame in `slot`, the one the core draws into, can go to the thread */
static inline bool vk_turn_ready(const vk_turn *t, int slot)
{
	return slot >= 0 && slot < 3 && t->drawn_fd[slot] >= 0 && t->shown;
}

/* The host stopped presenting: a frame that comes later is held */
static inline void vk_turn_stop(vk_turn *t)
{
	t->shown = false;
}

/* The slot given to the core for its next frame: the fd of a frame held in
 * it, for the caller to close, or -1 */
static inline int vk_turn_given(vk_turn *t, int slot)
{
	int fd = t->drawn_fd[slot];

	t->drawn_fd[slot] = -1;
	return fd;
}

#endif
