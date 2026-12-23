/* Cores that draw with Vulkan: libretro's Vulkan hardware rendering, with
 * the frame shown by the port's OpenGL ES, as every other GPU frame is.
 *
 * The PSP: PPSSPP on the RK3326's Mali-G31 is held back by its GPU on
 * OpenGL ES (Panfrost), and runs on Vulkan (PanVK) at the speed the games
 * want there. A standalone PPSSPP on the Pixel 2, the same scenes: Tekken 6
 * at 100% of its speed against 76% on OpenGL ES, GTA Vice City Stories at
 * 95% against 72% (2026-12-20). So the core draws with Vulkan here, and
 * Diatom keeps every thing it does for a game on top: its menu, shaders and
 * borders, states, the panel's turn.
 *
 * With no copy of the frame: the core draws into images it shares
 * (mk/patches/ppsspp-shared-swapchain.patch, src/diatom_vk.h), dma-bufs the
 * port imports once as its slots' textures (port/vk_gpu.h); each frame's end
 * goes over as a sync file, which the GPU waits on before the port draws the
 * frame. A copy cost 1.5 ms at 1x and 4.1 ms at 2x on the Pixel 2.
 *
 * The loader is opened (dlopen) only when a core asks for Vulkan, so every
 * other core runs with no Vulkan library mapped; the driver's opt-ins (the
 * port's, diatom_port_vk_env) are in the environment only while the
 * instance and the core's device are made.
 *
 * Before the first Vulkan game of a run, the whole chain is tried once
 * (diatom_vk_ready): the loader, a device, an image exported, imported into
 * GL and read back after a sync file. A core told no draws with OpenGL ES,
 * and the log says which step failed and why. */
#include <dlfcn.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>

#include "diatom.h"
#include "libretro_vulkan.h"
#include "vkshare.h"

/* Every call Diatom makes, loaded through the loader's vkGetInstanceProcAddr
 * (instance ones) and vkGetDeviceProcAddr (device ones) */
#define VK_INSTANCE_CALLS(X) \
	X(vkDestroyInstance) X(vkEnumeratePhysicalDevices) X(vkGetPhysicalDeviceQueueFamilyProperties) \
	X(vkEnumerateDeviceExtensionProperties) X(vkCreateDevice) X(vkGetDeviceProcAddr) \
	X(vkGetPhysicalDeviceMemoryProperties) X(vkCreateHeadlessSurfaceEXT) X(vkDestroySurfaceKHR)
#define VK_DEVICE_CALLS(X) \
	X(vkDestroyDevice) X(vkGetDeviceQueue) X(vkQueueSubmit) X(vkQueueWaitIdle) X(vkDeviceWaitIdle) \
	X(vkCreateSemaphore) X(vkDestroySemaphore) X(vkGetSemaphoreFdKHR) \
	X(vkCreateImage) X(vkDestroyImage) X(vkGetImageMemoryRequirements) X(vkAllocateMemory) \
	X(vkFreeMemory) X(vkBindImageMemory) X(vkGetMemoryFdKHR) X(vkGetImageSubresourceLayout) \
	X(vkCreateCommandPool) X(vkDestroyCommandPool) X(vkAllocateCommandBuffers) \
	X(vkBeginCommandBuffer) X(vkEndCommandBuffer) X(vkCmdPipelineBarrier) X(vkCmdClearColorImage)

#define VK_DECLARE(n) static PFN_##n p_##n;
VK_INSTANCE_CALLS(VK_DECLARE)
VK_DEVICE_CALLS(VK_DECLARE)

static void                     *g_lib;
static PFN_vkGetInstanceProcAddr p_gipa;
static PFN_vkCreateInstance      p_vkCreateInstance;

/* Asked of the instance, where the loader has them: the surface the core is
 * given (headless: the frame goes through the port, never to a display of
 * Vulkan's own), and the capability queries the shared images need */
static const char *const g_instance_exts[] = {
	"VK_KHR_surface", "VK_EXT_headless_surface", "VK_KHR_display",
	"VK_KHR_get_physical_device_properties2", "VK_KHR_get_surface_capabilities2",
	"VK_KHR_external_memory_capabilities", "VK_KHR_external_semaphore_capabilities",
};
/* Asked of the device: a dma-buf of an image of a known layout (LINEAR, by
 * its DRM modifier), handed to another API, and a frame's end as a sync
 * file. The first four are what the sharing cannot do without. */
static const char *const g_device_exts[] = {
	"VK_KHR_external_memory_fd", "VK_EXT_external_memory_dma_buf",
	"VK_EXT_image_drm_format_modifier", "VK_KHR_external_semaphore_fd",
	"VK_KHR_external_memory", "VK_KHR_image_format_list", "VK_KHR_sampler_ycbcr_conversion",
	"VK_KHR_bind_memory2", "VK_KHR_get_memory_requirements2", "VK_KHR_dedicated_allocation",
	"VK_KHR_maintenance1", "VK_KHR_external_semaphore", "VK_EXT_queue_family_foreign",
};
#define DEVICE_EXTS_NEEDED 4

static void logf_(diatom_log_level l, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void logf_(diatom_log_level l, const char *fmt, ...)
{
	char buf[320];
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(buf, sizeof buf, fmt, ap);
	va_end(ap);
	diatom_port_log(l, buf);
}

/* ---- the loader, the instance, the device ------------------------------- */

static bool vk_open(char *why, size_t n)
{
	g_lib = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
	if (!g_lib) {
		snprintf(why, n, "no Vulkan loader (%s)", dlerror());
		return false;
	}
	p_gipa = (PFN_vkGetInstanceProcAddr)dlsym(g_lib, "vkGetInstanceProcAddr");
	p_vkCreateInstance = p_gipa ? (PFN_vkCreateInstance)p_gipa(VK_NULL_HANDLE, "vkCreateInstance") : NULL;
	if (!p_vkCreateInstance) {
		snprintf(why, n, "the Vulkan loader has no vkCreateInstance");
		dlclose(g_lib);
		g_lib = NULL;
		return false;
	}
	return true;
}

static void vk_close(void)
{
	if (g_lib) dlclose(g_lib);
	g_lib = NULL;
	p_gipa = NULL;
	p_vkCreateInstance = NULL;
}

/* The instance, with the extensions of g_instance_exts the loader has */
static VkInstance vk_instance(const VkApplicationInfo *app, char *why, size_t n)
{
	PFN_vkEnumerateInstanceExtensionProperties enum_ext =
		(PFN_vkEnumerateInstanceExtensionProperties)p_gipa(VK_NULL_HANDLE, "vkEnumerateInstanceExtensionProperties");
	VkApplicationInfo own = { VK_STRUCTURE_TYPE_APPLICATION_INFO, NULL, "Diatom", 1, "Diatom", 1,
	                          VK_API_VERSION_1_0 };
	VkExtensionProperties have[64];
	uint32_t nhave = 64, non = 0, i, j;
	const char *on[sizeof g_instance_exts / sizeof g_instance_exts[0]];
	VkInstanceCreateInfo ci = { .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
	VkInstance inst = VK_NULL_HANDLE;
	VkResult r;

	if (enum_ext && enum_ext(NULL, &nhave, have) < 0) nhave = 0;
	for (i = 0; i < sizeof g_instance_exts / sizeof g_instance_exts[0]; i++)
		for (j = 0; j < nhave; j++)
			if (!strcmp(have[j].extensionName, g_instance_exts[i])) { on[non++] = g_instance_exts[i]; break; }
	ci.pApplicationInfo = app ? app : &own;
	ci.enabledExtensionCount = non;
	ci.ppEnabledExtensionNames = on;
	r = p_vkCreateInstance(&ci, NULL, &inst);
	if (r != VK_SUCCESS) {
		snprintf(why, n, "no Vulkan instance (%d)", r);
		return VK_NULL_HANDLE;
	}
#define VK_LOAD_I(c) p_##c = (PFN_##c)p_gipa(inst, #c);
	VK_INSTANCE_CALLS(VK_LOAD_I)
	if (!p_vkEnumeratePhysicalDevices || !p_vkCreateDevice || !p_vkGetDeviceProcAddr) {
		snprintf(why, n, "the Vulkan instance lacks its calls");
		if (p_vkDestroyInstance) p_vkDestroyInstance(inst, NULL);
		return VK_NULL_HANDLE;
	}
	return inst;
}

/* The first GPU with a graphics queue, and that queue's family */
static VkPhysicalDevice vk_gpu(VkInstance inst, uint32_t *qf, char *why, size_t n)
{
	VkPhysicalDevice gpus[4];
	VkQueueFamilyProperties q[8];
	uint32_t ngpu = 4, nq, g, i;

	if (p_vkEnumeratePhysicalDevices(inst, &ngpu, gpus) < 0 || !ngpu) {
		snprintf(why, n, "no Vulkan GPU (is the driver's opt-in set?)");
		return VK_NULL_HANDLE;
	}
	for (g = 0; g < ngpu; g++) {
		nq = 8;
		p_vkGetPhysicalDeviceQueueFamilyProperties(gpus[g], &nq, q);
		for (i = 0; i < nq; i++)
			if (q[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) { *qf = i; return gpus[g]; }
	}
	snprintf(why, n, "no Vulkan GPU with a graphics queue");
	return VK_NULL_HANDLE;
}

/* g_device_exts that the GPU has, into on[]; false when one of the first
 * DEVICE_EXTS_NEEDED is missing */
static bool vk_device_exts(VkPhysicalDevice gpu, const char **on, uint32_t *non, char *why, size_t n)
{
	VkExtensionProperties have[256];
	uint32_t nhave = 256, i, j;

	*non = 0;
	if (p_vkEnumerateDeviceExtensionProperties(gpu, NULL, &nhave, have) < 0) nhave = 0;
	for (i = 0; i < sizeof g_device_exts / sizeof g_device_exts[0]; i++) {
		for (j = 0; j < nhave && strcmp(have[j].extensionName, g_device_exts[i]); j++) {}
		if (j < nhave) on[(*non)++] = g_device_exts[i];
		else if (i < DEVICE_EXTS_NEEDED) {
			snprintf(why, n, "the GPU lacks %s", g_device_exts[i]);
			return false;
		}
	}
	return true;
}

static void vk_device_calls(VkDevice dev)
{
#define VK_LOAD_D(c) p_##c = (PFN_##c)p_vkGetDeviceProcAddr(dev, #c);
	VK_DEVICE_CALLS(VK_LOAD_D)
}

static uint32_t vk_memory_type(VkPhysicalDevice gpu, uint32_t bits)
{
	VkPhysicalDeviceMemoryProperties mp;
	uint32_t i;

	p_vkGetPhysicalDeviceMemoryProperties(gpu, &mp);
	for (i = 0; i < mp.memoryTypeCount; i++)
		if ((bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT))
			return i;
	for (i = 0; i < mp.memoryTypeCount; i++)
		if (bits & (1u << i)) return i;
	return 0;
}

static VkSemaphore vk_export_semaphore(VkDevice dev)
{
	VkExportSemaphoreCreateInfo ex = { VK_STRUCTURE_TYPE_EXPORT_SEMAPHORE_CREATE_INFO, NULL,
	                                   VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_SYNC_FD_BIT };
	VkSemaphoreCreateInfo ci = { VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO, &ex, 0 };
	VkSemaphore s = VK_NULL_HANDLE;

	if (p_vkCreateSemaphore(dev, &ci, NULL, &s) != VK_SUCCESS) return VK_NULL_HANDLE;
	return s;
}

static int vk_sync_fd(VkDevice dev, VkSemaphore s)
{
	VkSemaphoreGetFdInfoKHR gi = { VK_STRUCTURE_TYPE_SEMAPHORE_GET_FD_INFO_KHR, NULL, s,
	                               VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_SYNC_FD_BIT };
	int fd = -1;

	if (p_vkGetSemaphoreFdKHR(dev, &gi, &fd) != VK_SUCCESS) return -1;
	return fd;
}

/* ---- the boot's check ------------------------------------------------------ */

/* A 64x64 image as the core's will be (LINEAR, exportable, a dedicated
 * allocation), cleared to a colour, its dma-buf and its end handed to the
 * port, which reads it back in GL (diatom_port_gpu_image_check) */
static bool vk_check_chain(VkPhysicalDevice gpu, VkDevice dev, uint32_t qf, char *why, size_t n)
{
	const uint32_t W = 64, H = 64;
	const uint64_t linear = 0;   /* DRM_FORMAT_MOD_LINEAR */
	VkImageDrmFormatModifierListCreateInfoEXT ml = {
		VK_STRUCTURE_TYPE_IMAGE_DRM_FORMAT_MODIFIER_LIST_CREATE_INFO_EXT, NULL, 1, &linear };
	VkExternalMemoryImageCreateInfo ext = { VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO, &ml,
	                                        VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT };
	VkImageCreateInfo ici = { VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, &ext, 0, VK_IMAGE_TYPE_2D,
		VK_FORMAT_R8G8B8A8_UNORM, { W, H, 1 }, 1, 1, VK_SAMPLE_COUNT_1_BIT,
		VK_IMAGE_TILING_DRM_FORMAT_MODIFIER_EXT,
		VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
		VK_SHARING_MODE_EXCLUSIVE, 0, NULL, VK_IMAGE_LAYOUT_UNDEFINED };
	VkImage img = VK_NULL_HANDLE;
	VkDeviceMemory mem = VK_NULL_HANDLE;
	VkCommandPool pool = VK_NULL_HANDLE;
	VkCommandBuffer cb = VK_NULL_HANDLE;
	VkSemaphore sem = VK_NULL_HANDLE;
	VkQueue q;
	VkMemoryRequirements req;
	int mem_fd = -1, sync_fd = -1;
	bool ok = false;

	p_vkGetDeviceQueue(dev, qf, 0, &q);
	if (p_vkCreateImage(dev, &ici, NULL, &img) != VK_SUCCESS) {
		snprintf(why, n, "no shareable LINEAR RGBA8 image");
		goto out;
	}
	p_vkGetImageMemoryRequirements(dev, img, &req);
	{
		VkMemoryDedicatedAllocateInfo ded = { VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO, NULL, img,
		                                      VK_NULL_HANDLE };
		VkExportMemoryAllocateInfo ex = { VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO, &ded,
		                                  VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT };
		VkMemoryAllocateInfo ai = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &ex, req.size,
		                            vk_memory_type(gpu, req.memoryTypeBits) };
		VkMemoryGetFdInfoKHR gi = { VK_STRUCTURE_TYPE_MEMORY_GET_FD_INFO_KHR, NULL, VK_NULL_HANDLE,
		                            VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT };

		if (p_vkAllocateMemory(dev, &ai, NULL, &mem) != VK_SUCCESS ||
		    p_vkBindImageMemory(dev, img, mem, 0) != VK_SUCCESS) {
			snprintf(why, n, "no memory for the shared image");
			goto out;
		}
		gi.memory = mem;
		if (p_vkGetMemoryFdKHR(dev, &gi, &mem_fd) != VK_SUCCESS || mem_fd < 0) {
			snprintf(why, n, "the shared image's dma-buf not exported");
			goto out;
		}
	}
	{
		VkCommandPoolCreateInfo pci = { VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, NULL, 0, qf };
		VkCommandBufferAllocateInfo cai = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, NULL,
		                                    VK_NULL_HANDLE, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1 };
		VkCommandBufferBeginInfo bi = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, NULL,
		                                VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, NULL };
		VkImageSubresourceRange all = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
		VkImageMemoryBarrier to_dst = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, NULL, 0,
			VK_ACCESS_TRANSFER_WRITE_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
			VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, img, all };
		/* Released to GL, as the core's images are (VK_QUEUE_FAMILY_FOREIGN_EXT) */
		VkImageMemoryBarrier to_gl = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, NULL,
			VK_ACCESS_TRANSFER_WRITE_BIT, 0, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_GENERAL,
			qf, VK_QUEUE_FAMILY_FOREIGN_EXT, img, all };
		VkClearColorValue colour = { .float32 = { 0x11 / 255.0f, 0x22 / 255.0f, 0x33 / 255.0f, 1.0f } };
		VkSubmitInfo si = { .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO };

		pci.queueFamilyIndex = qf;
		if (p_vkCreateCommandPool(dev, &pci, NULL, &pool) != VK_SUCCESS) {
			snprintf(why, n, "no command pool");
			goto out;
		}
		cai.commandPool = pool;
		sem = vk_export_semaphore(dev);
		if (p_vkAllocateCommandBuffers(dev, &cai, &cb) != VK_SUCCESS || sem == VK_NULL_HANDLE) {
			snprintf(why, n, "no command buffer or no exportable semaphore");
			goto out;
		}
		p_vkBeginCommandBuffer(cb, &bi);
		p_vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0,
		                       0, NULL, 0, NULL, 1, &to_dst);
		p_vkCmdClearColorImage(cb, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &colour, 1, &all);
		p_vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0,
		                       0, NULL, 0, NULL, 1, &to_gl);
		p_vkEndCommandBuffer(cb);
		si.commandBufferCount = 1;
		si.pCommandBuffers = &cb;
		si.signalSemaphoreCount = 1;
		si.pSignalSemaphores = &sem;
		if (p_vkQueueSubmit(q, 1, &si, VK_NULL_HANDLE) != VK_SUCCESS) {
			snprintf(why, n, "the test image's clear not submitted");
			goto out;
		}
		sync_fd = vk_sync_fd(dev, sem);
		if (sync_fd < 0) {
			snprintf(why, n, "no sync file for the clear's end");
			goto out;
		}
	}
	{
		VkImageSubresource sub = { VK_IMAGE_ASPECT_MEMORY_PLANE_0_BIT_EXT, 0, 0 };
		VkSubresourceLayout lay;
		diatom_gpu_images gi;

		p_vkGetImageSubresourceLayout(dev, img, &sub, &lay);
		memset(&gi, 0, sizeof gi);
		gi.w = (int)W;
		gi.h = (int)H;
		gi.fourcc = DIATOM_VK_FOURCC_ABGR8888;
		gi.count = 1;
		gi.img[0].fd = mem_fd;
		gi.img[0].modifier = linear;
		gi.img[0].offset = (uint32_t)lay.offset;
		gi.img[0].pitch = (uint32_t)lay.rowPitch;
		ok = diatom_port_gpu_image_check(&gi, sync_fd, 0xff332211u, why, n);
	}
out:
	if (sync_fd >= 0) close(sync_fd);
	if (mem_fd >= 0) close(mem_fd);
	p_vkDeviceWaitIdle(dev);
	if (sem) p_vkDestroySemaphore(dev, sem, NULL);
	if (pool) p_vkDestroyCommandPool(dev, pool, NULL);
	if (img) p_vkDestroyImage(dev, img, NULL);
	if (mem) p_vkFreeMemory(dev, mem, NULL);
	return ok;
}

static int g_ready = -1;   /* the check's answer this run: -1 not tried */

bool diatom_vk_offered(const diatom_port_caps *caps)
{
	return caps && caps->gpu && caps->vulkan;
}

bool diatom_vk_ready(const diatom_port_caps *caps)
{
	char why[200] = "";
	const char *step = "the loader";
	VkInstance inst = VK_NULL_HANDLE;
	VkPhysicalDevice gpu;
	VkDevice dev = VK_NULL_HANDLE;
	const char *on[sizeof g_device_exts / sizeof g_device_exts[0]];
	uint32_t non = 0, qf = 0;
	uint64_t t0 = diatom_port_now_us();

	if (g_ready >= 0) return g_ready;
	if (!diatom_vk_offered(caps)) return false;   /* not tried: never offered */
	g_ready = 0;
	diatom_port_vk_env(true);
	if (!vk_open(why, sizeof why)) goto out;
	step = "the instance";
	inst = vk_instance(NULL, why, sizeof why);
	if (!inst) goto out;
	step = "the GPU";
	gpu = vk_gpu(inst, &qf, why, sizeof why);
	if (!gpu || !vk_device_exts(gpu, on, &non, why, sizeof why)) goto out;
	step = "the device";
	{
		float prio = 1.0f;
		VkDeviceQueueCreateInfo qci = { VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, NULL, 0, qf, 1, &prio };
		VkDeviceCreateInfo dci = { VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, NULL, 0, 1, &qci, 0, NULL,
		                           non, on, NULL };
		VkResult r = p_vkCreateDevice(gpu, &dci, NULL, &dev);

		if (r != VK_SUCCESS) {
			snprintf(why, sizeof why, "no device (%d)", r);
			dev = VK_NULL_HANDLE;
			goto out;
		}
	}
	diatom_port_vk_env(false);
	vk_device_calls(dev);
	step = "the shared image";
	g_ready = vk_check_chain(gpu, dev, qf, why, sizeof why);
out:
	diatom_port_vk_env(false);
	if (dev) p_vkDestroyDevice(dev, NULL);
	if (inst) p_vkDestroyInstance(inst, NULL);
	vk_close();
	if (g_ready)
		logf_(DIATOM_LOG_INFO, "vk: the Vulkan check passed in %llu ms: Vulkan cores draw with it",
		      (unsigned long long)((diatom_port_now_us() - t0) / 1000));
	else
		logf_(DIATOM_LOG_WARN, "vk: the Vulkan check failed at %s: %s; Vulkan cores draw with OpenGL ES "
		      "this run", step, why);
	return g_ready;
}

/* ---- a Vulkan core's context ---------------------------------------------- */

static const struct retro_hw_render_context_negotiation_interface_vulkan *g_neg;
static struct retro_hw_render_interface_vulkan g_iface;
static struct retro_vulkan_context g_ctx;
static VkInstance       g_inst;
static VkSurfaceKHR     g_surface;
static bool             g_live;
static bool             g_drew;                    /* the core presented a frame since the start; its thread sets it */
static VkSemaphore      g_sem[DIATOM_GPU_SLOTS];   /* each slot's frame's end, exported */
static uint64_t         g_image[DIATOM_GPU_SLOTS]; /* each slot's VkImage, as set_image names it */
static pthread_mutex_t  g_queue_mx;                /* recursive: lock_queue's, every submit's */
static pthread_mutex_t  g_mx = PTHREAD_MUTEX_INITIALIZER;   /* the pending list, the command buffers */
static vkshare_pending  g_pending;
static VkCommandBuffer  g_cmds[16];
static unsigned         g_ncmds;

static void vk_lock(void *handle)   { (void)handle; pthread_mutex_lock(&g_queue_mx); }
static void vk_unlock(void *handle) { (void)handle; pthread_mutex_unlock(&g_queue_mx); }

static uint32_t vk_mask(void *handle)
{
	(void)handle;
	return (1u << DIATOM_GPU_SLOTS) - 1;
}

/* The slot the core draws its frame into: the port's, which never hands
 * over one whose frame is on the panel or on its way there */
static void vk_wait_index(void *handle)
{
	(void)handle;
	diatom_port_gpu_slot();
}

static uint32_t vk_index(void *handle)
{
	int i;

	(void)handle;
	i = diatom_port_gpu_slot();
	return i < 0 ? 0 : (uint32_t)i;
}

/* The image is free now: the port gave its slot only once GL was done
 * reading it (vk_wait_index), so the core's wait is answered at once */
static void vk_signal(void *handle, VkSemaphore s)
{
	VkSubmitInfo si = { .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO };

	(void)handle;
	if (!s) return;
	si.signalSemaphoreCount = 1;
	si.pSignalSemaphores = &s;
	pthread_mutex_lock(&g_queue_mx);
	p_vkQueueSubmit(g_ctx.queue, 1, &si, VK_NULL_HANDLE);
	pthread_mutex_unlock(&g_queue_mx);
}

static void vk_set_cmds(void *handle, uint32_t n, const VkCommandBuffer *cmds)
{
	(void)handle;
	pthread_mutex_lock(&g_mx);
	for (g_ncmds = 0; g_ncmds < n && g_ncmds < sizeof g_cmds / sizeof g_cmds[0]; g_ncmds++)
		g_cmds[g_ncmds] = cmds[g_ncmds];
	pthread_mutex_unlock(&g_mx);
}

/* The frame is drawn once the core's semaphores signal: a batch of no work
 * waits on them and signals the slot's own semaphore, whose sync file goes
 * to the port. With no semaphores the batch still comes after the core's
 * last submit, which its signal covers. */
static void vk_set_image(void *handle, const struct retro_vulkan_image *image, uint32_t nsem,
                         const VkSemaphore *sems, uint32_t src_queue_family)
{
	VkPipelineStageFlags stages[8];
	VkCommandBuffer cmds[16];
	VkSubmitInfo si = { .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO };
	uint64_t vkimg = image ? (uint64_t)(uintptr_t)image->create_info.image : 0;
	int slot = -1, i, fd;
	bool known = false;
	unsigned ncmds;

	(void)handle;
	(void)src_queue_family;
	__atomic_store_n(&g_drew, true, __ATOMIC_RELAXED);
	pthread_mutex_lock(&g_mx);
	for (i = 0; i < DIATOM_GPU_SLOTS; i++) {
		if (g_image[i]) known = true;
		if (g_image[i] && g_image[i] == vkimg) slot = i;
	}
	pthread_mutex_unlock(&g_mx);
	/* A frame drawn into images the port has not taken yet (the core made
	 * new ones since the last frame) is not shown: the host takes them at
	 * its next frame, and the core's next frame is */
	if (slot < 0 && known) return;
	if (slot < 0) slot = diatom_port_gpu_slot();
	if (slot < 0) return;
	if (nsem > 8) nsem = 8;
	for (i = 0; i < (int)nsem; i++) stages[i] = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
	pthread_mutex_lock(&g_mx);
	ncmds = g_ncmds;
	memcpy(cmds, g_cmds, sizeof cmds[0] * ncmds);
	g_ncmds = 0;
	pthread_mutex_unlock(&g_mx);
	si.waitSemaphoreCount = nsem;
	si.pWaitSemaphores = sems;
	si.pWaitDstStageMask = stages;
	si.commandBufferCount = ncmds;
	si.pCommandBuffers = cmds;
	si.signalSemaphoreCount = 1;
	si.pSignalSemaphores = &g_sem[slot];
	pthread_mutex_lock(&g_queue_mx);
	p_vkQueueSubmit(g_ctx.queue, 1, &si, VK_NULL_HANDLE);
	pthread_mutex_unlock(&g_queue_mx);
	fd = vk_sync_fd(g_ctx.device, g_sem[slot]);
	diatom_port_gpu_drawn(slot, fd);
}

bool diatom_vk_negotiation(const void *iface)
{
	const struct retro_hw_render_context_negotiation_interface_vulkan *n = iface;

	if (!n || n->interface_type != RETRO_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_VULKAN ||
	    n->interface_version < 1)
		return false;
	g_neg = n;
	return true;
}

bool diatom_vk_images(const struct diatom_vk_images *in)
{
	char why[160] = "";
	bool ok;

	pthread_mutex_lock(&g_mx);
	ok = vkshare_pend(&g_pending, in, 4096, 4096, why, sizeof why);
	pthread_mutex_unlock(&g_mx);
	if (!ok) logf_(DIATOM_LOG_ERROR, "vk: the core's shared images refused: %s", why);
	return ok;
}

void diatom_vk_frame(void)
{
	diatom_gpu_images imgs;
	uint64_t image[DIATOM_GPU_SLOTS];
	bool got;

	if (!g_live) return;
	pthread_mutex_lock(&g_mx);
	got = vkshare_collect(&g_pending, &imgs, image);
	pthread_mutex_unlock(&g_mx);
	if (!got) return;
	got = diatom_port_gpu_images(&imgs);
	pthread_mutex_lock(&g_mx);
	if (got) memcpy(g_image, image, sizeof g_image);
	else memset(g_image, 0, sizeof g_image);
	pthread_mutex_unlock(&g_mx);
}

bool diatom_vk_start(const diatom_gpu_spec *spec)
{
	char why[200] = "";
	const char *on[sizeof g_device_exts / sizeof g_device_exts[0]];
	uint32_t non = 0, qf = 0, i;
	VkPhysicalDevice gpu;
	pthread_mutexattr_t ma;
	diatom_gpu_spec s = *spec;

	pthread_mutexattr_init(&ma);
	pthread_mutexattr_settype(&ma, PTHREAD_MUTEX_RECURSIVE);
	pthread_mutex_init(&g_queue_mx, &ma);
	pthread_mutexattr_destroy(&ma);
	memset(&g_ctx, 0, sizeof g_ctx);
	memset(g_image, 0, sizeof g_image);
	__atomic_store_n(&g_drew, false, __ATOMIC_RELAXED);
	diatom_port_vk_env(true);
	if (!vk_open(why, sizeof why)) goto fail;
	g_inst = vk_instance(g_neg && g_neg->get_application_info ? g_neg->get_application_info() : NULL,
	                     why, sizeof why);
	if (!g_inst) goto fail;
	gpu = vk_gpu(g_inst, &qf, why, sizeof why);
	if (!gpu || !vk_device_exts(gpu, on, &non, why, sizeof why)) goto fail;
	{
		VkHeadlessSurfaceCreateInfoEXT hs = { .sType = VK_STRUCTURE_TYPE_HEADLESS_SURFACE_CREATE_INFO_EXT };

		if (!p_vkCreateHeadlessSurfaceEXT ||
		    p_vkCreateHeadlessSurfaceEXT(g_inst, &hs, NULL, &g_surface) != VK_SUCCESS) {
			snprintf(why, sizeof why, "no headless surface for the core");
			goto fail;
		}
	}
	if (g_neg && g_neg->create_device) {
		VkPhysicalDeviceFeatures none;

		memset(&none, 0, sizeof none);
		if (!g_neg->create_device(&g_ctx, g_inst, gpu, g_surface, p_gipa, on, non, NULL, 0, &none) ||
		    !g_ctx.device) {
			snprintf(why, sizeof why, "the core made no device");
			goto fail;
		}
	} else {
		float prio = 1.0f;
		VkDeviceQueueCreateInfo qci = { VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, NULL, 0, qf, 1, &prio };
		VkDeviceCreateInfo dci = { VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, NULL, 0, 1, &qci, 0, NULL,
		                           non, on, NULL };

		if (p_vkCreateDevice(gpu, &dci, NULL, &g_ctx.device) != VK_SUCCESS) {
			snprintf(why, sizeof why, "no device");
			goto fail;
		}
		g_ctx.gpu = gpu;
		g_ctx.queue_family_index = qf;
		vk_device_calls(g_ctx.device);
		p_vkGetDeviceQueue(g_ctx.device, qf, 0, &g_ctx.queue);
	}
	diatom_port_vk_env(false);
	vk_device_calls(g_ctx.device);
	for (i = 0; i < DIATOM_GPU_SLOTS; i++) {
		g_sem[i] = vk_export_semaphore(g_ctx.device);
		if (!g_sem[i]) {
			snprintf(why, sizeof why, "no exportable semaphore");
			goto fail;
		}
	}
	memset(&g_iface, 0, sizeof g_iface);
	g_iface.interface_type = RETRO_HW_RENDER_INTERFACE_VULKAN;
	g_iface.interface_version = RETRO_HW_RENDER_INTERFACE_VULKAN_VERSION;
	g_iface.instance = g_inst;
	g_iface.gpu = g_ctx.gpu ? g_ctx.gpu : gpu;
	g_iface.device = g_ctx.device;
	g_iface.get_device_proc_addr = p_vkGetDeviceProcAddr;
	g_iface.get_instance_proc_addr = p_gipa;
	g_iface.queue = g_ctx.queue;
	g_iface.queue_index = g_ctx.queue_family_index;
	g_iface.set_image = vk_set_image;
	g_iface.get_sync_index = vk_index;
	g_iface.get_sync_index_mask = vk_mask;
	g_iface.set_command_buffers = vk_set_cmds;
	g_iface.wait_sync_index = vk_wait_index;
	g_iface.lock_queue = vk_lock;
	g_iface.unlock_queue = vk_unlock;
	g_iface.set_signal_semaphore = vk_signal;
	s.shared = true;
	if (!diatom_port_gpu_begin(&s)) {
		snprintf(why, sizeof why, "the port made no GPU frames for it");
		goto fail;
	}
	g_live = true;
	logf_(DIATOM_LOG_INFO, "vk: the core's Vulkan device is up, queue family %u", g_iface.queue_index);
	return true;
fail:
	diatom_port_vk_env(false);
	g_ready = 0;
	logf_(DIATOM_LOG_ERROR, "vk: no Vulkan context for the core: %s; Vulkan cores draw with OpenGL ES "
	      "this run", why);
	/* What was made stays until the core has put its game down, which frees
	 * its own things on this device (hw.c, then diatom_vk_end) */
	g_live = true;
	return false;
}

bool diatom_vk_shown(void)
{
	int i;
	bool shown = false;

	pthread_mutex_lock(&g_mx);
	for (i = 0; i < DIATOM_GPU_SLOTS; i++) shown = shown || g_image[i];
	pthread_mutex_unlock(&g_mx);
	if (shown) return true;
	g_ready = 0;
	logf_(DIATOM_LOG_ERROR, "vk: the core's frames cannot be shown; Vulkan cores draw with OpenGL ES this run");
	return false;
}

void diatom_vk_idle(void)
{
	if (!g_live || !g_ctx.queue) return;
	pthread_mutex_lock(&g_queue_mx);
	p_vkQueueWaitIdle(g_ctx.queue);
	pthread_mutex_unlock(&g_queue_mx);
}

void diatom_vk_end(void)
{
	int i;

	if (!g_live) return;
	diatom_vk_idle();
	for (i = 0; i < DIATOM_GPU_SLOTS; i++) {
		if (g_sem[i] && g_ctx.device) p_vkDestroySemaphore(g_ctx.device, g_sem[i], NULL);
		g_sem[i] = VK_NULL_HANDLE;
	}
	if (g_ctx.device) {
		if (g_neg && g_neg->destroy_device) g_neg->destroy_device();
		else p_vkDestroyDevice(g_ctx.device, NULL);
	}
	if (g_surface && p_vkDestroySurfaceKHR) p_vkDestroySurfaceKHR(g_inst, g_surface, NULL);
	if (g_inst && p_vkDestroyInstance) p_vkDestroyInstance(g_inst, NULL);
	pthread_mutex_lock(&g_mx);
	vkshare_drop(&g_pending);
	g_ncmds = 0;
	pthread_mutex_unlock(&g_mx);
	diatom_port_vk_env(false);
	vk_close();
	memset(&g_ctx, 0, sizeof g_ctx);
	memset(&g_iface, 0, sizeof g_iface);
	memset(g_image, 0, sizeof g_image);
	g_surface = VK_NULL_HANDLE;
	g_inst = VK_NULL_HANDLE;
	g_neg = NULL;
	g_live = false;
}

bool diatom_vk_booting(void)
{
	return g_live && !__atomic_load_n(&g_drew, __ATOMIC_RELAXED);
}

const void *diatom_vk_interface(void)
{
	return g_live ? &g_iface : NULL;
}
