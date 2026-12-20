/* A Vulkan core's shared images (src/diatom_vk.h's DIATOM_ENV_VK_IMAGES),
 * checked and put in the order of the port's slots (diatom_gpu_images),
 * with no Vulkan and no GL: src/vkhw.c hands the result to the port. */
#ifndef DIATOM_VKSHARE_H
#define DIATOM_VKSHARE_H

#include <stdbool.h>
#include <stddef.h>

#include "diatom_port.h"
#include "diatom_vk.h"

/* The list `in` taken into `out`, image i the one at sync index i, when it
 * is whole: its version, 1 to `slots` images, each at a sync index of its
 * own below `slots` with an fd, a size of 1 to max_w x max_h, a pitch of a
 * row at least, and ABGR8888. Else false, and `why` names the field. The
 * fds are copied as they are, not dup'd. */
bool vkshare_take(const struct diatom_vk_images *in, int slots, int max_w, int max_h,
                  diatom_gpu_images *out, char *why, size_t n);

/* A list taken from the core (on any thread) and not yet handed to the port
 * (on the host's, at its next frame): its own dups of the core's fds, and
 * each slot's VkImage. Zeroed, it holds none. */
typedef struct {
	bool              has;
	diatom_gpu_images imgs;
	uint64_t          image[DIATOM_GPU_SLOTS];
} vkshare_pending;

/* `in` taken (vkshare_take) and its fds dup'd into `p`, in place of a list
 * still pending there, which is closed. False, and nothing taken, for a
 * list vkshare_take refuses or an fd that would not dup. */
bool vkshare_pend(vkshare_pending *p, const struct diatom_vk_images *in, int max_w, int max_h,
                  char *why, size_t n);
/* The pending list moved out, its fds the caller's from here on; false
 * when none is pending */
bool vkshare_collect(vkshare_pending *p, diatom_gpu_images *out, uint64_t image[DIATOM_GPU_SLOTS]);
/* A pending list closed and forgotten */
void vkshare_drop(vkshare_pending *p);

#endif
