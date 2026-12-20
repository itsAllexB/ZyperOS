/* ZyperOS's own environment calls for a core that draws with Vulkan, and
 * shares the images it draws into with the frontend, so the frame reaches
 * the panel with no copy (src/vkhw.c, port/vk_gpu.h). PPSSPP's libretro core
 * asks them (mk/patches/ppsspp-shared-swapchain.patch, which carries this
 * file's definitions as they are here). A frontend that does not answer
 * leaves the core as it is upstream.
 *
 *   DIATOM_ENV_VK_OFFERED  bool *, out: this handheld shows Vulkan cores
 *                          (the port can, and the system has a driver); the
 *                          core leaves Vulkan out of its options where not
 *   DIATOM_ENV_VK_READY    bool *, out: this boot's Vulkan check passed
 *                          (run at the first ask); a core told no draws with
 *                          OpenGL ES, and a yes means Diatom wants its
 *                          images shared
 *   DIATOM_ENV_VK_IMAGES   const struct diatom_vk_images *, in: the images
 *                          the core draws into, one per sync index, after it
 *                          made them (and again whenever it makes new ones);
 *                          Diatom takes its own copy of each fd
 *
 * Numbers in libretro's private range, after the Link Cable's 0x5A4C and
 * 0x5A4D (src/diatom.h). */
#ifndef DIATOM_VK_H
#define DIATOM_VK_H

#include <stdint.h>

#define DIATOM_ENV_VK_OFFERED (0x20000 | 0x5A56)   /* RETRO_ENVIRONMENT_PRIVATE | 0x5A56 */
#define DIATOM_ENV_VK_READY   (0x20000 | 0x5A57)
#define DIATOM_ENV_VK_IMAGES  (0x20000 | 0x5A58)

#define DIATOM_VK_IMAGES_VERSION  1
#define DIATOM_VK_IMAGES_MAX      3
/* DRM_FORMAT_ABGR8888, VK_FORMAT_R8G8B8A8_UNORM's bytes */
#define DIATOM_VK_FOURCC_ABGR8888 0x34324241u

struct diatom_vk_image {
	int      fd;        /* the image's memory as a dma-buf; Diatom takes its own dup */
	uint32_t index;     /* the sync index it is drawn at */
	uint64_t image;     /* the VkImage, as set_image names it */
	uint64_t modifier;  /* DRM format modifier, 0 = linear */
	uint32_t offset;    /* plane 0, bytes */
	uint32_t pitch;
};

struct diatom_vk_images {
	uint32_t version;   /* DIATOM_VK_IMAGES_VERSION */
	uint32_t count;     /* 1..DIATOM_VK_IMAGES_MAX, one per sync index */
	uint32_t width, height;
	uint32_t fourcc;    /* DIATOM_VK_FOURCC_ABGR8888 */
	struct diatom_vk_image images[DIATOM_VK_IMAGES_MAX];
};

#endif
