/* A Vulkan start that fails (src/hw.c): the core's game is put down while its
 * device is still there, then the port's frames and the device go, and the
 * same game can start again on OpenGL ES. The Vulkan half and the port are
 * stand-ins that note the order they are called in. */
#include <stdio.h>
#include <string.h>

#include "diatom.h"

static char g_order[128];
static bool g_start_ok, g_shown_ok, g_gl_ok = true;
static int  g_fails;

static void note(const char *s) { strcat(g_order, s); strcat(g_order, " "); }

bool diatom_vk_ready(const diatom_port_caps *c) { return c->vulkan; }
bool diatom_vk_start(const diatom_gpu_spec *s) { (void)s; note("vk_start"); return g_start_ok; }
bool diatom_vk_shown(void) { return g_shown_ok; }
void diatom_vk_frame(void) {}
void diatom_vk_idle(void) { note("idle"); }
void diatom_vk_end(void) { note("vk_end"); }
bool diatom_port_gpu_begin(const diatom_gpu_spec *s) { (void)s; note("gl_begin"); return g_gl_ok; }
void diatom_port_gpu_end(void) { note("gpu_end"); }
uintptr_t diatom_port_gpu_target(void) { return 7; }
void *diatom_port_gpu_proc(const char *n) { (void)n; return NULL; }

static void av_info(struct retro_system_av_info *av) { memset(av, 0, sizeof *av); }
static void unload(void) { note("unload"); }
static void run(void) {}
static void reset(void) { note("reset"); }
static void destroy(void) { note("destroy"); }

static void check(const char *name, bool ok)
{
	printf("  %s %s\n", ok ? "ok  " : "FAIL", name);
	if (!ok) g_fails++;
}

static void order(const char *name, const char *want)
{
	bool ok = !strcmp(g_order, want);

	check(name, ok);
	if (!ok) printf("       got  %s\n       want %s\n", g_order, want);
}

static bool start(diatom_core *c, enum retro_hw_context_type type)
{
	static const diatom_port_caps caps = { .gpu = true, .vulkan = true };
	struct retro_hw_render_callback cb = { .context_type = type, .context_reset = reset,
	                                       .context_destroy = destroy };

	g_order[0] = '\0';
	diatom_hw_load_begin();
	if (!diatom_hw_request(&cb, &caps)) return false;
	return diatom_hw_start(c);
}

int main(void)
{
	diatom_core c;

	memset(&c, 0, sizeof c);
	c.get_system_av_info = av_info;
	c.unload_game = unload;
	c.run = run;

	g_start_ok = false;
	check("no Vulkan context: the start fails", !start(&c, RETRO_HW_CONTEXT_VULKAN));
	order("the game goes before the device", "vk_start unload gpu_end vk_end ");
	check("and the game can load again", diatom_hw_vulkan_failed());
	check("nothing is left up", !diatom_hw_active() && c.run == run);

	check("the next start, on OpenGL ES", start(&c, RETRO_HW_CONTEXT_OPENGLES3));
	check("is not a failed Vulkan one", !diatom_hw_vulkan_failed() && diatom_hw_active());
	diatom_hw_unload();

	g_start_ok = true;
	g_shown_ok = false;
	check("images refused: the start fails", !start(&c, RETRO_HW_CONTEXT_VULKAN));
	order("the core was told, then all of it goes", "vk_start reset unload idle destroy gpu_end vk_end ");
	check("and the game can load again", diatom_hw_vulkan_failed());
	check("the core's own run is back", !diatom_hw_active() && c.run == run);

	g_shown_ok = true;
	check("images shown: the game starts", start(&c, RETRO_HW_CONTEXT_VULKAN) && diatom_hw_active());
	order("with nothing taken down", "vk_start reset ");
	diatom_hw_unload();

	g_gl_ok = false;
	check("OpenGL ES that fails is not tried again",
	      !start(&c, RETRO_HW_CONTEXT_OPENGLES3) && !diatom_hw_vulkan_failed());
	order("its game put down once", "gl_begin unload ");
	return g_fails ? 1 : 0;
}
