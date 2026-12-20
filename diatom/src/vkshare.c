/* A Vulkan core's shared images, checked (src/vkshare.h). */
#include <stdio.h>
#include <string.h>

#include "vkshare.h"

bool vkshare_take(const struct diatom_vk_images *in, int slots, int max_w, int max_h,
                  diatom_gpu_images *out, char *why, size_t n)
{
	diatom_gpu_images got;
	bool seen[DIATOM_GPU_SLOTS] = { false };
	uint32_t i;

	if (slots > DIATOM_GPU_SLOTS) slots = DIATOM_GPU_SLOTS;
	if (!in || in->version != DIATOM_VK_IMAGES_VERSION) {
		snprintf(why, n, "version %u, not %d", in ? in->version : 0, DIATOM_VK_IMAGES_VERSION);
		return false;
	}
	if (in->count < 1 || in->count > (uint32_t)slots || in->count > DIATOM_VK_IMAGES_MAX) {
		snprintf(why, n, "count %u, not 1 to %d", in->count, slots);
		return false;
	}
	if (in->width < 1 || in->width > (uint32_t)max_w) {
		snprintf(why, n, "width %u, not 1 to %d", in->width, max_w);
		return false;
	}
	if (in->height < 1 || in->height > (uint32_t)max_h) {
		snprintf(why, n, "height %u, not 1 to %d", in->height, max_h);
		return false;
	}
	if (in->fourcc != DIATOM_VK_FOURCC_ABGR8888) {
		snprintf(why, n, "fourcc 0x%08x, not ABGR8888", in->fourcc);
		return false;
	}
	memset(&got, 0, sizeof got);
	got.w = (int)in->width;
	got.h = (int)in->height;
	got.fourcc = in->fourcc;
	got.count = (int)in->count;
	for (i = 0; i < in->count; i++) {
		const struct diatom_vk_image *im = &in->images[i];

		if (im->fd < 0) {
			snprintf(why, n, "image %u's fd is %d", i, im->fd);
			return false;
		}
		if (im->index >= in->count || seen[im->index]) {
			snprintf(why, n, "image %u's sync index %u is past the %u or taken twice",
			         i, im->index, in->count);
			return false;
		}
		if (im->pitch < in->width * 4) {
			snprintf(why, n, "image %u's pitch %u is under a row of %u", i, im->pitch, in->width * 4);
			return false;
		}
		seen[im->index] = true;
		got.img[im->index].fd = im->fd;
		got.img[im->index].modifier = im->modifier;
		got.img[im->index].offset = im->offset;
		got.img[im->index].pitch = im->pitch;
	}
	*out = got;
	return true;
}
