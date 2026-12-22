// SPDX-License-Identifier: GPL-3.0-or-later
/*
 * crusty-mesa: lets PortMaster's Westonpack draw with Mesa.
 *
 * Westonpack (weston_pkg_0.2) runs weston on its `drm` backend over Crusty, a
 * library preloaded into it that stands in for libdrm, libgbm, libEGL and
 * libudev: weston gets Crusty's pretend display, and Crusty draws on the real
 * one through SDL. The libraries under SDL need the real calls, so Crusty
 * looks at who calls: a caller inside a library it was told of
 * (register_backend) is passed on to the system's, any other gets the pretend
 * display. It knows of libEGL, libmali and libSDL2, which is all there is on a
 * system with Mali's own driver. Mesa is more libraries than that, and each
 * got the pretend display ("failed to get driver name for fd"), so SDL had no
 * EGL and weston stopped ("failed to initialize egl").
 *
 * Crusty opens $CRUSTY_LIBUDEV at its start, before anything draws. This is
 * the file it opens (sd/<device>/portmaster.txt): it tells Crusty of Mesa's
 * libraries, and has the system's libudev under it, so the udev calls Crusty
 * looks up in it are the real ones.
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <stddef.h>

#ifndef LIBDIR
#define LIBDIR "/usr/lib"
#endif

__attribute__((constructor)) static void start(void)
{
	/* Each library by its file, and what Crusty looks for in
	 * /proc/self/maps to know it: a part of its path, the first match
	 * taken, so with the slash (Crusty's own folder is crusty_gbm).
	 *
	 * libgbm first, and for all to use: Crusty's libgbm.so.1, which is
	 * first on the library path, lacks calls Mesa's libEGL makes
	 * (gbm_bo_create_with_modifiers2, gbm_bo_get_bpp...), and without
	 * them it does not load. libEGL_mesa brings in libgallium, whose name
	 * carries Mesa's version. */
	static const struct { const char *file, *name[2]; } lib[] = {
		{ LIBDIR "/libgbm.so.1", { "/libgbm.so" } },
		{ LIBDIR "/libEGL.so.1", { "/libEGL.so" } },
		{ LIBDIR "/libEGL_mesa.so.0", { "/libEGL_mesa.so", "/libgallium-" } },
		{ LIBDIR "/gbm/dri_gbm.so", { "/dri_gbm.so" } },
	};
	void (*tell)(const char *) = (void (*)(const char *))dlsym(RTLD_DEFAULT, "register_backend");

	if (!tell)
		return; /* not Crusty's process */
	for (size_t i = 0; i < sizeof lib / sizeof *lib; i++) {
		/* Never closed: Crusty keeps where each one is */
		if (!dlopen(lib[i].file, RTLD_NOW | (i ? 0 : RTLD_GLOBAL)))
			continue;
		for (int n = 0; n < 2 && lib[i].name[n]; n++)
			tell(lib[i].name[n]);
	}
}
