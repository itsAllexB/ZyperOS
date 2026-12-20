/* A Vulkan core's shared images (src/vkshare.h): the list the core hands
 * over with DIATOM_ENV_VK_IMAGES (src/diatom_vk.h), taken into the port's
 * slots when it is whole, refused with the field that is wrong when it is
 * not. Offline: src/vkshare.c alone. */
#include <stdio.h>
#include <string.h>

#include "vkshare.h"

static int g_fail, g_pass;

static void ck(int cond, const char *what)
{
	if (cond) { g_pass++; return; }
	g_fail++;
	printf("  FAIL %s\n", what);
}

/* Three images, at 480x272, handed over out of their sync order */
static struct diatom_vk_images good(void)
{
	struct diatom_vk_images l;
	static const int fd[3] = { 10, 11, 12 };
	static const unsigned idx[3] = { 2, 0, 1 };
	int i;

	memset(&l, 0, sizeof l);
	l.version = DIATOM_VK_IMAGES_VERSION;
	l.count = 3;
	l.width = 480;
	l.height = 272;
	l.fourcc = DIATOM_VK_FOURCC_ABGR8888;
	for (i = 0; i < 3; i++) {
		l.images[i].fd = fd[i];
		l.images[i].index = idx[i];
		l.images[i].image = 0x1000u + (unsigned)i;
		l.images[i].modifier = 0;
		l.images[i].offset = 0;
		l.images[i].pitch = 480 * 4;
	}
	return l;
}

/* The list refused, and its reason naming `field` */
static void refused(const struct diatom_vk_images *l, const char *field, const char *what)
{
	diatom_gpu_images out;
	char why[160] = "";
	bool ok = vkshare_take(l, DIATOM_GPU_SLOTS, 1024, 1024, &out, why, sizeof why);

	if (ok || !strstr(why, field)) printf("  (why: \"%s\")\n", why);
	ck(!ok && strstr(why, field) != NULL, what);
}

int main(void)
{
	struct diatom_vk_images l = good();
	diatom_gpu_images out;
	char why[160] = "";

	memset(&out, 0, sizeof out);
	ck(vkshare_take(&l, DIATOM_GPU_SLOTS, 1024, 1024, &out, why, sizeof why), "a whole list of three is taken");
	ck(out.count == 3 && out.w == 480 && out.h == 272 && out.fourcc == DIATOM_VK_FOURCC_ABGR8888,
	   "its size, format and count");
	ck(out.img[0].fd == 11 && out.img[1].fd == 12 && out.img[2].fd == 10,
	   "each image in the slot of its sync index");
	ck(out.img[0].pitch == 480 * 4 && out.img[0].modifier == 0 && out.img[0].offset == 0,
	   "with its pitch, modifier and offset");

	l = good(); l.version = 2;                         refused(&l, "version", "a list of another version");
	l = good(); l.count = 0;                           refused(&l, "count", "a list of none");
	l = good(); l.count = 4;                           refused(&l, "count", "a list of four");
	l = good(); l.images[1].fd = -1;                   refused(&l, "fd", "an image with no fd");
	l = good(); l.images[1].index = 2;                 refused(&l, "index", "two images at one sync index");
	l = good(); l.images[1].index = 3;                 refused(&l, "index", "a sync index past the slots");
	l = good(); l.width = 0;                           refused(&l, "width", "no width");
	l = good(); l.width = 1100;                        refused(&l, "width", "wider than the port's largest");
	l = good(); l.height = 1100;                       refused(&l, "height", "taller than the port's largest");
	l = good(); l.images[2].pitch = 480 * 4 - 4;       refused(&l, "pitch", "a row shorter than the width");
	l = good(); l.fourcc = 0x34325258; /* XR24 */      refused(&l, "fourcc", "another format");

	printf("vkshare-test: %d passed, %d failed\n", g_pass, g_fail);
	return g_fail ? 1 : 0;
}
