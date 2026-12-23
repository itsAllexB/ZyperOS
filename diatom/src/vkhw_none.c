/* No Vulkan cores on this port's build (src/vkhw.c is the one with them,
 * port/pixel2.mk's VKHW): a core that asks for Vulkan is told no, and draws
 * with OpenGL ES where it can. */
#include "diatom.h"

bool diatom_vk_offered(const diatom_port_caps *caps) { (void)caps; return false; }
bool diatom_vk_ready(const diatom_port_caps *caps) { (void)caps; return false; }
bool diatom_vk_negotiation(const void *iface) { (void)iface; return false; }
bool diatom_vk_images(const struct diatom_vk_images *in) { (void)in; return false; }
bool diatom_vk_start(const diatom_gpu_spec *spec) { (void)spec; return false; }
void diatom_vk_frame(void) {}
void diatom_vk_idle(void) {}
void diatom_vk_end(void) {}
bool diatom_vk_booting(void) { return false; }
bool diatom_vk_shown(void) { return false; }
const void *diatom_vk_interface(void) { return NULL; }
