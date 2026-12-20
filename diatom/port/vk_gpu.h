/* GPU frames drawn by a Vulkan core into images it shares (src/vkhw.c):
 * the port half. Each image, a dma-buf, is imported once as the texture of
 * its mailbox slot, so the frame reaches the panel with no copy: on the
 * Pixel 2 a copy of the PSP's frame cost 1.5 ms at 1x and 4.1 ms at 2x
 * (2026-12-20). A frame's end comes as a sync file, which the presenting
 * thread turns into an EGL fence and waits on on the GPU, as it waits on an
 * OpenGL ES core's fence (gpu_frame_ready). The slots keep their roles and
 * their turn-taking (port/gles_gpu.h), so the core never draws into the
 * frame on the panel.
 *
 * Included by port/gles_gpu.h before its functions, which take this path
 * when the core said so (diatom_gpu_spec.shared). Plain EGL: no Vulkan here.
 * A port shows Vulkan cores (caps.vulkan) only where it says so and the
 * system has a Vulkan driver (vk_gpu_driver_present). */

#include <dirent.h>

#ifndef EGL_LINUX_DMA_BUF_EXT
#define EGL_LINUX_DMA_BUF_EXT              0x3270
#define EGL_LINUX_DRM_FOURCC_EXT           0x3271
#define EGL_DMA_BUF_PLANE0_FD_EXT          0x3272
#define EGL_DMA_BUF_PLANE0_OFFSET_EXT      0x3273
#define EGL_DMA_BUF_PLANE0_PITCH_EXT       0x3274
#endif
#ifndef EGL_DMA_BUF_PLANE0_MODIFIER_LO_EXT
#define EGL_DMA_BUF_PLANE0_MODIFIER_LO_EXT 0x3443
#define EGL_DMA_BUF_PLANE0_MODIFIER_HI_EXT 0x3444
#endif
#ifndef EGL_SYNC_NATIVE_FENCE_ANDROID
#define EGL_SYNC_NATIVE_FENCE_ANDROID      0x3144
#define EGL_SYNC_NATIVE_FENCE_FD_ANDROID   0x3145
#endif

typedef void *(*vk_gpu_create_image_fn)(EGLDisplay, EGLContext, EGLenum, EGLClientBuffer, const EGLint *);
typedef EGLBoolean (*vk_gpu_destroy_image_fn)(EGLDisplay, void *);
typedef void (*vk_gpu_target_tex_fn)(GLenum, void *);

/* The port's driver opt-ins, "NAME=VALUE" each, NULL at the end
 * (diatom_port_vk_env); none unless the port names them */
#ifndef VK_GPU_ENV
#define VK_GPU_ENV NULL
#endif

static bool                    g_gpu_shared;     /* the core draws with Vulkan, into these */
static void                   *g_gpu_eglimg[MAILBOX_FRAMES];
static int                     g_gpu_img_fd[MAILBOX_FRAMES] = { -1, -1, -1 };
static int                     g_gpu_drawn_fd[MAILBOX_FRAMES] = { -1, -1, -1 };   /* under g_mx */
static int                     g_gpu_read_fd = -1;   /* the last presented frame's end, for gpu_read; under g_mx */
/* How the core's frames are shown, as the host's last present_gpu said:
 * the frame's size, where it goes, its filter and the planes. The core's
 * own thread publishes each frame with these when it presents it. Under
 * g_mx. */
static struct {
	bool          set;
	int           w, h;
	diatom_rect   dst;
	diatom_filter filter;
	int           strength;
	diatom_plane  planes[DIATOM_PLANES_MAX];
	int           nplanes;
} g_vk_look;
static vk_gpu_create_image_fn  p_create_image;
static vk_gpu_destroy_image_fn p_destroy_image;
static vk_gpu_target_tex_fn    p_target_tex;

/* A Vulkan driver the loader would find: the files VK_DRIVER_FILES or
 * VK_ICD_FILENAMES name (a test kit's), else an ICD file where the image
 * installs them */
static bool vk_gpu_driver_present(void)
{
	static const char *const vars[] = { "VK_DRIVER_FILES", "VK_ICD_FILENAMES" };
	DIR *d;
	struct dirent *e;
	bool found = false;
	size_t i;

	for (i = 0; i < sizeof vars / sizeof vars[0]; i++) {
		const char *v = getenv(vars[i]);
		char one[512];
		const char *p, *q;

		for (p = v; p && *p; p = *q ? q + 1 : q) {
			size_t n;

			q = strchr(p, ':');
			if (!q) q = p + strlen(p);
			n = (size_t)(q - p);
			if (n && n < sizeof one) {
				memcpy(one, p, n);
				one[n] = '\0';
				if (access(one, R_OK) == 0) return true;
			}
		}
		if (v && *v) return false;      /* named, and none of them there */
	}
	d = opendir("/usr/share/vulkan/icd.d");
	if (!d) return false;
	while (!found && (e = readdir(d)) != NULL) {
		size_t n = strlen(e->d_name);

		found = n > 5 && !strcmp(e->d_name + n - 5, ".json");
	}
	closedir(d);
	return found;
}

void diatom_port_vk_env(bool on)
{
	static const char *const env[] = { VK_GPU_ENV };
	size_t i;

	for (i = 0; env[i]; i++) {
		const char *eq = strchr(env[i], '=');
		char name[64];

		if (!eq || (size_t)(eq - env[i]) >= sizeof name) continue;
		memcpy(name, env[i], (size_t)(eq - env[i]));
		name[eq - env[i]] = '\0';
		if (on) setenv(name, eq + 1, 1);
		else unsetenv(name);
	}
}

static bool vk_gpu_procs(void)
{
	const char *ext = eglQueryString(g_egl_display, EGL_EXTENSIONS);

	if (!ext || !strstr(ext, "EGL_EXT_image_dma_buf_import_modifiers") ||
	    !strstr(ext, "EGL_ANDROID_native_fence_sync") || !strstr(ext, "EGL_KHR_wait_sync"))
		return false;
	if (!p_create_image) {
		p_create_image  = (vk_gpu_create_image_fn)eglGetProcAddress("eglCreateImageKHR");
		p_destroy_image = (vk_gpu_destroy_image_fn)eglGetProcAddress("eglDestroyImageKHR");
		p_target_tex    = (vk_gpu_target_tex_fn)eglGetProcAddress("glEGLImageTargetTexture2DOES");
	}
	return p_create_image && p_destroy_image && p_target_tex && sync_procs();
}

/* One image as an EGLImage; the fd stays the caller's */
static void *vk_gpu_import(const diatom_gpu_images *im, int i)
{
	const diatom_gpu_image *g = &im->img[i];
	EGLint a[] = {
		EGL_WIDTH, im->w, EGL_HEIGHT, im->h,
		EGL_LINUX_DRM_FOURCC_EXT, (EGLint)im->fourcc,
		EGL_DMA_BUF_PLANE0_FD_EXT, g->fd,
		EGL_DMA_BUF_PLANE0_OFFSET_EXT, (EGLint)g->offset,
		EGL_DMA_BUF_PLANE0_PITCH_EXT, (EGLint)g->pitch,
		EGL_DMA_BUF_PLANE0_MODIFIER_LO_EXT, (EGLint)(g->modifier & 0xffffffffu),
		EGL_DMA_BUF_PLANE0_MODIFIER_HI_EXT, (EGLint)(g->modifier >> 32),
		EGL_NONE
	};

	return p_create_image(g_egl_display, EGL_NO_CONTEXT, EGL_LINUX_DMA_BUF_EXT, NULL, a);
}

static void vk_gpu_close(int *fd)
{
	if (*fd >= 0) close(*fd);
	*fd = -1;
}

/* Every image and fd let go: at the end, and before a new list */
static void vk_gpu_release(void)
{
	int i;

	for (i = 0; i < MAILBOX_FRAMES; i++) {
		if (g_gpu_eglimg[i]) p_destroy_image(g_egl_display, g_gpu_eglimg[i]);
		g_gpu_eglimg[i] = NULL;
		vk_gpu_close(&g_gpu_img_fd[i]);
	}
}

/* The core's images into the slots' textures, on the host's thread with the
 * core's context current. The fds are the port's from here on. */
bool diatom_port_gpu_images(const diatom_gpu_images *im)
{
	void *img[MAILBOX_FRAMES] = { NULL };
	int i, n = im ? im->count : 0;

	if (g_gpu_ctx == EGL_NO_CONTEXT || !g_gpu_shared || !vk_gpu_procs() || n != MAILBOX_FRAMES) {
		port_logf(DIATOM_LOG_ERROR, PORT_NAME ": the Vulkan core's %d images refused "
		          "(no shared GPU frames, no dma-buf import, or not %d of them)", n, MAILBOX_FRAMES);
		for (i = 0; i < n; i++) { int fd = im->img[i].fd; vk_gpu_close(&fd); }
		return false;
	}
	for (i = 0; i < n; i++) {
		img[i] = vk_gpu_import(im, i);
		if (!img[i]) {
			port_logf(DIATOM_LOG_ERROR, PORT_NAME ": the Vulkan core's image %d not imported (0x%x)",
			          i, eglGetError());
			while (i-- > 0) p_destroy_image(g_egl_display, img[i]);
			for (i = 0; i < n; i++) { int fd = im->img[i].fd; vk_gpu_close(&fd); }
			return false;
		}
	}
	/* Nothing of the old images may still be on its way to the panel */
	drain();
	vk_gpu_release();
	for (i = 0; i < n; i++) {
		glBindTexture(GL_TEXTURE_2D, g_gpu_tex[i]);
		p_target_tex(GL_TEXTURE_2D, img[i]);
		g_gpu_eglimg[i] = img[i];
		g_gpu_img_fd[i] = im->img[i].fd;
	}
	glBindTexture(GL_TEXTURE_2D, 0);
	g_gpu_w = im->w;
	g_gpu_h = im->h;
	port_logf(DIATOM_LOG_INFO, PORT_NAME ": GPU frames from a Vulkan core, %d shared images of %dx%d",
	          n, im->w, im->h);
	return glGetError() == GL_NO_ERROR;
}

/* The slot the core's next frame goes into: any thread (the core asks from
 * its own) */
int diatom_port_gpu_slot(void)
{
	EGLSyncKHR done;
	int i;

	if (g_gpu_ctx == EGL_NO_CONTEXT || !g_gpu_shared) return -1;
	i = gpu_take_slot(&done);
	wait_sync(done);
	return i;
}

/* The slot being drawn, handed to the thread once its frame is drawn (its
 * sync file came) and the host has said how frames are shown. Either one
 * may come first: the core presents from its own thread, at its own time
 * (PPSSPP's render thread, a frame or two behind its emulation). */
static void vk_gpu_publish_drawn(void)
{
	diatom_plane planes[DIATOM_PLANES_MAX];
	diatom_rect dst;
	diatom_filter filter;
	int i, fd, w, h, strength, nplanes;

	pthread_mutex_lock(&g_mx);
	i = g_gpu_drawing;
	if (i < 0 || g_gpu_drawn_fd[i] < 0 || !g_vk_look.set) {
		pthread_mutex_unlock(&g_mx);
		return;
	}
	fd = g_gpu_drawn_fd[i];
	g_gpu_drawn_fd[i] = -1;
	w = g_vk_look.w < g_gpu_w ? g_vk_look.w : g_gpu_w;
	h = g_vk_look.h < g_gpu_h ? g_vk_look.h : g_gpu_h;
	dst = g_vk_look.dst;
	filter = g_vk_look.filter;
	strength = g_vk_look.strength;
	nplanes = g_vk_look.nplanes;
	if (nplanes) memcpy(planes, g_vk_look.planes, sizeof planes[0] * (size_t)nplanes);
	/* For gpu_read, which reads the last frame once it is drawn */
	vk_gpu_close(&g_gpu_read_fd);
	g_gpu_read_fd = dup(fd);
	pthread_mutex_unlock(&g_mx);
	gpu_publish(i, w, h, dst, filter, strength, planes, nplanes, EGL_NO_SYNC_KHR, fd);
}

/* How the core's frames are shown, from the host's present_gpu (its
 * thread: the planes and the strength are its own) */
static void vk_gpu_look(int w, int h, diatom_rect dst, diatom_filter filter)
{
	pthread_mutex_lock(&g_mx);
	g_vk_look.w = w;
	g_vk_look.h = h;
	g_vk_look.dst = dst;
	g_vk_look.filter = filter;
	g_vk_look.strength = g_strength;
	g_vk_look.nplanes = g_nplanes;
	if (g_nplanes) memcpy(g_vk_look.planes, g_planes, sizeof g_planes[0] * (size_t)g_nplanes);
	g_vk_look.set = true;
	pthread_mutex_unlock(&g_mx);
	vk_gpu_publish_drawn();          /* a frame drawn before the first look */
}

/* The frame in `slot` is drawn once sync_fd signals: any thread, the core's
 * present. The port owns the fd. */
void diatom_port_gpu_drawn(int slot, int sync_fd)
{
	static bool told;

	if (slot < 0 || slot >= MAILBOX_FRAMES || !g_gpu_shared) {
		vk_gpu_close(&sync_fd);
		return;
	}
	pthread_mutex_lock(&g_mx);
	if (slot != g_gpu_drawing && !told) {
		told = true;
		port_logf(DIATOM_LOG_WARN, PORT_NAME ": the Vulkan core drew slot %d, given %d", slot, g_gpu_drawing);
	}
	vk_gpu_close(&g_gpu_drawn_fd[slot]);
	g_gpu_drawn_fd[slot] = sync_fd;
	pthread_mutex_unlock(&g_mx);
	vk_gpu_publish_drawn();
}

/* The boot's Vulkan check, its GL half (src/vkhw.c, diatom_vk_ready): image
 * 0 imported in a context of its own, read after the GPU waits for sync_fd,
 * its first pixel `rgba` (R in the low byte, as GL reads it). The fds are
 * the caller's. On the host's thread; whatever was current is again after. */
bool diatom_port_gpu_image_check(const diatom_gpu_images *im, int sync_fd, uint32_t rgba,
                                 char *why, size_t n)
{
	EGLint attribs[] = { EGL_CONTEXT_MAJOR_VERSION, 3, EGL_NONE };
	EGLContext prev = eglGetCurrentContext(), ctx;
	EGLSurface prev_draw = eglGetCurrentSurface(EGL_DRAW), prev_read = eglGetCurrentSurface(EGL_READ);
	EGLSyncKHR s = EGL_NO_SYNC_KHR;
	GLuint tex = 0, fb = 0;
	uint8_t px[4] = { 0 };
	void *img = NULL;
	bool ok = false;
	int fd = -1;

	if (!g_thread_running || g_egl_context == EGL_NO_CONTEXT) {
		snprintf(why, n, "no display");
		return false;
	}
	if (!vk_gpu_procs()) {
		snprintf(why, n, "EGL lacks dma-buf import with modifiers, native fences or GPU waits");
		return false;
	}
	ctx = eglCreateContext(g_egl_display, g_egl_config, EGL_NO_CONTEXT, attribs);
	if (ctx == EGL_NO_CONTEXT || !eglMakeCurrent(g_egl_display, EGL_NO_SURFACE, EGL_NO_SURFACE, ctx)) {
		snprintf(why, n, "no OpenGL ES 3 context of its own (0x%x)", eglGetError());
		if (ctx != EGL_NO_CONTEXT) eglDestroyContext(g_egl_display, ctx);
		return false;
	}
	img = vk_gpu_import(im, 0);
	if (!img) {
		snprintf(why, n, "the image not imported (0x%x)", eglGetError());
		goto out;
	}
	glGenTextures(1, &tex);
	glBindTexture(GL_TEXTURE_2D, tex);
	p_target_tex(GL_TEXTURE_2D, img);
	glGenFramebuffers(1, &fb);
	glBindFramebuffer(GL_FRAMEBUFFER, fb);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
	if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
		snprintf(why, n, "the imported image is not readable");
		goto out;
	}
	fd = dup(sync_fd);
	{
		EGLint sa[] = { EGL_SYNC_NATIVE_FENCE_FD_ANDROID, fd, EGL_NONE };

		s = p_create_sync(g_egl_display, EGL_SYNC_NATIVE_FENCE_ANDROID, sa);
	}
	if (s == EGL_NO_SYNC_KHR) {
		snprintf(why, n, "the sync file not taken as a fence (0x%x)", eglGetError());
		goto out;
	}
	fd = -1;                            /* EGL's now */
	p_server_wait(g_egl_display, s, 0);
	glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
	if (glGetError() != GL_NO_ERROR) {
		snprintf(why, n, "the imported image not read");
		goto out;
	}
	if (((uint32_t)px[0] | (uint32_t)px[1] << 8 | (uint32_t)px[2] << 16 | (uint32_t)px[3] << 24) != rgba) {
		snprintf(why, n, "GL read %02x%02x%02x%02x where Vulkan wrote %08x (RGBA)",
		         px[0], px[1], px[2], px[3], rgba);
		goto out;
	}
	ok = true;
out:
	if (s != EGL_NO_SYNC_KHR) p_destroy_sync(g_egl_display, s);
	vk_gpu_close(&fd);
	if (fb) glDeleteFramebuffers(1, &fb);
	if (tex) glDeleteTextures(1, &tex);
	if (img) p_destroy_image(g_egl_display, img);
	eglMakeCurrent(g_egl_display, prev_draw, prev_read, prev);
	eglDestroyContext(g_egl_display, ctx);
	return ok;
}
