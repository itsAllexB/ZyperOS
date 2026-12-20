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

#endif
