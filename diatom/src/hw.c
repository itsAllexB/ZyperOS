/* Cores that draw with the GPU: libretro's hardware rendering, OpenGL ES, and
 * Vulkan where the port shows Vulkan cores (src/vkhw.c).
 *
 * Every core Diatom ran drew in software until the Dreamcast. Flycast draws
 * with OpenGL ES and has no software renderer worth playing, and the one that
 * runs Crazy Taxi 2 smoothly on the Pixel 2 is the 2021 libretro core (ROGUE
 * OS's), against about 21 fps for the standalone Flycast 2.7 here, whose
 * emulation thread sat at 99% of a core (measured 2026-11-04).
 *
 * The libretro half lives here; the port does the GL (diatom_port.h, GPU
 * frames). A core asks during retro_load_game (SET_HW_RENDER) and is answered
 * at once, but nothing is created until the load has succeeded: the frames'
 * size is the game's max geometry, which a core knows only then. Then the
 * context goes up on this thread, the core's context_reset runs, and the
 * frame loop presents GPU frames instead of pixels until the game is stopped.
 */
#include <stdio.h>
#include <string.h>

#include "diatom.h"

static struct retro_hw_render_callback g_hw;
static bool g_asked;            /* this load asked for the GPU */
static bool g_vulkan;           /* and for Vulkan (src/vkhw.c) */
static bool g_live;             /* the context is up and the core was told */
static bool g_vk_failed;        /* this load asked for Vulkan and did not get its frames shown */

/* The core's own retro_run, while hw_run stands in for it */
static diatom_core *g_core;
static void       (*g_core_run)(void);

/* The framebuffer's name, as the port's turn to the frame's texture gave it
 * on this thread (hw_run, diatom_hw_start). The same name all session. */
static uintptr_t    g_fb;

/* In place of the core's retro_run while its context is up, so every place
 * that runs a frame (the loop, the warmup, fast forward) does this too.
 *
 * Before the frame: its texture under the framebuffer. A core may read the
 * framebuffer's name once and never ask again (glsm does), so the turn to
 * the next texture has to come from here. */
static void hw_run(void)
{
	if (g_vulkan) {
		/* The images a Vulkan core made since (its first ones in
		 * context_reset, new ones when it makes them again), taken before
		 * the frame and before the frame it drew goes on */
		diatom_vk_frame();
		g_core_run();
		diatom_vk_frame();
		return;
	}
	g_fb = diatom_port_gpu_target();
	g_core_run();
}

/* The name alone, with no GL call and no turn: a core may ask from a thread
 * of its own. PPSSPP does, from its emulation thread (libretro.cpp's
 * EmuFrame), which has no context: the port's turn ran there attached
 * nothing, yet marked the texture attached, and every frame was drawn into
 * the last one's texture while the new one went to the panel, black
 * (2026-11-12). The turn is hw_run's, on this thread, before each frame. */
static uintptr_t hw_framebuffer(void)
{
	return g_fb;
}

static retro_proc_address_t hw_proc(const char *sym)
{
	return (retro_proc_address_t)diatom_port_gpu_proc(sym);
}

bool diatom_hw_request(struct retro_hw_render_callback *cb, const diatom_port_caps *caps)
{
	if (!caps || !caps->gpu) {
		printf("diatom: the core asked for the GPU, which this device's port does not draw\n");
		return false;
	}
	switch (cb->context_type) {
	case RETRO_HW_CONTEXT_OPENGLES2:
	case RETRO_HW_CONTEXT_OPENGLES3:
	case RETRO_HW_CONTEXT_OPENGLES_VERSION:
		g_vulkan = false;
		break;
	case RETRO_HW_CONTEXT_VULKAN:
		/* Where the port shows Vulkan cores and this run's check of the
		 * chain passed (run here if the core did not ask first) */
		if (!diatom_vk_ready(caps)) {
			printf("diatom: the core asked for Vulkan, which this run cannot give it\n");
			return false;
		}
		g_vulkan = true;
		break;
	default:
		/* OpenGL proper: none here. A core that asks for several in turn
		 * (Flycast does) comes back with the next. */
		return false;
	}
	cb->get_current_framebuffer = hw_framebuffer;
	cb->get_proc_address = hw_proc;
	g_hw = *cb;
	g_asked = true;
	return true;
}

void diatom_hw_load_begin(void)
{
	g_asked = false;
	g_vulkan = false;
	g_vk_failed = false;
}

bool diatom_hw_vulkan_failed(void)
{
	return g_vk_failed;
}

/* A start that failed, taken back in the order of a game's end: the core's
 * game first, then what the port and Vulkan made. PPSSPP frees its Vulkan
 * things in retro_unload_game, on the device it was given, so the device and
 * the instance end after it. */
static bool hw_start_failed(diatom_core *c)
{
	const bool vulkan = g_vulkan;

	fprintf(stderr, "diatom: no GPU context for the core\n");
	c->unload_game();
	if (g_live) {
		diatom_hw_unload();
	} else if (vulkan) {
		diatom_port_gpu_end();
		diatom_vk_end();
	}
	g_vulkan = false;
	g_asked = false;
	g_vk_failed = vulkan;
	return false;
}

bool diatom_hw_start(diatom_core *c)
{
	struct retro_system_av_info av;
	diatom_gpu_spec spec;

	if (!g_asked) return true;
	memset(&av, 0, sizeof av);
	c->get_system_av_info(&av);
	spec.major   = g_hw.context_type == RETRO_HW_CONTEXT_OPENGLES2 ? 2
	             : g_hw.context_type == RETRO_HW_CONTEXT_OPENGLES3 ? 3
	             : (int)g_hw.version_major;
	spec.max_w   = (int)av.geometry.max_width;
	spec.max_h   = (int)av.geometry.max_height;
	spec.depth   = g_hw.depth;
	spec.stencil = g_hw.stencil;
	/* libretro's flag, true for GL's own way up (Flycast's), false for a
	 * core that draws its first row at the top */
	spec.top_down = !g_hw.bottom_left_origin;
	spec.shared = false;
	if (g_vulkan ? !diatom_vk_start(&spec) : !diatom_port_gpu_begin(&spec)) return hw_start_failed(c);
	g_live = true;
	g_core = c;
	g_core_run = c->run;
	c->run = hw_run;
	if (g_vulkan) {
		/* The core makes its images in context_reset. With none of them
		 * shown the game would have sound and no picture. */
		if (g_hw.context_reset) g_hw.context_reset();
		diatom_vk_frame();
		return diatom_vk_shown() ? true : hw_start_failed(c);
	}
	/* For a core that asks as its context comes up, before its first frame */
	g_fb = diatom_port_gpu_target();
	if (g_hw.context_reset) g_hw.context_reset();
	return true;
}

void diatom_hw_unload(void)
{
	/* After retro_unload_game, as RetroArch does it, and with the context
	 * still current. Before it, flycast2021 stopped drawing at once, its
	 * emulation thread waited on a frame that never came, and the unload
	 * waited on that thread: Quit hung (2026-11-04). */
	if (!g_live) return;
	/* A Vulkan core's queue idle first; the images the port shows let go
	 * after the core's own things, and its device and the instance last */
	if (g_vulkan) diatom_vk_idle();
	if (g_hw.context_destroy) g_hw.context_destroy();
	diatom_port_gpu_end();
	if (g_vulkan) diatom_vk_end();
	g_vulkan = false;
	g_core->run = g_core_run;
	g_core = NULL;
	g_fb = 0;
	g_live = false;
	g_asked = false;
}

bool diatom_hw_active(void)
{
	return g_live;
}
