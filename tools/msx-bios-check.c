/* SPDX-License-Identifier: GPL-3.0-only */
/* An MSX2 cartridge on the BIOS files ZyperOS brings, on blueMSX as the card
 * has it (mk/msx-bios-check.sh, which says where each comes from).
 *
 *   msx-bios-check CORE EMPTY BIOS DIR
 *
 * EMPTY is a Bios/ with nothing in it and BIOS one as launch.sh fills it on a
 * card with no MSX file on it. DIR takes the cartridge, which is written here:
 * 16 KB, whose code calls the BIOS's INITXT (006C) and prints a line of X's
 * with CHPUT (00A2), so what is on the screen is the BIOS's work asked for by
 * the cartridge. No game needed. */
#include <dlfcn.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "libretro.h"

#define FRAMES 600   /* C-BIOS shows its logo for a few seconds first */

static const char *g_sys;
static enum retro_pixel_format g_fmt = RETRO_PIXEL_FORMAT_0RGB1555;
static int g_ink;    /* pixels of the last frame that are not its first one's color */

static void say(enum retro_log_level l, const char *f, ...)
{
	va_list a;

	(void)l;
	va_start(a, f);
	vfprintf(stderr, f, a);
	va_end(a);
}

static bool env(unsigned c, void *d)
{
	switch (c) {
	case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
	case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
		*(const char **)d = g_sys;
		return true;
	case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
		g_fmt = *(enum retro_pixel_format *)d;
		return true;
	case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
		((struct retro_log_callback *)d)->log = say;
		return true;
	case RETRO_ENVIRONMENT_GET_VARIABLE:
		((struct retro_variable *)d)->value = NULL;
		return false;
	case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
		*(bool *)d = false;
		return true;
	}
	return false;
}

static void video(const void *p, unsigned w, unsigned h, size_t pitch)
{
	const size_t bpp = g_fmt == RETRO_PIXEL_FORMAT_XRGB8888 ? 4 : 2;
	unsigned x, y;

	if (!p) return;
	g_ink = 0;
	for (y = 0; y < h; y++)
		for (x = 0; x < w; x++)
			g_ink += memcmp((const char *)p + y * pitch + x * bpp, p, bpp) != 0;
}

static void sample(int16_t l, int16_t r) { (void)l; (void)r; }
static size_t batch(const int16_t *d, size_t n) { (void)d; return n; }
static void poll(void) { }
static int16_t state(unsigned a, unsigned b, unsigned c, unsigned d) { (void)a; (void)b; (void)c; (void)d; return 0; }

/* The cartridge, `n` X's long */
static void cartridge(const char *path, int n)
{
	static const uint8_t code[] = {
		0xcd, 0x6c, 0x00,        /*      call INITXT */
		0x21, 0x22, 0x40,        /*      ld hl, 4022 */
		0x7e,                    /* one: ld a, (hl) */
		0xb7,                    /*      or a */
		0x28, 0x06,              /*      jr z, end */
		0xcd, 0xa2, 0x00,        /*      call CHPUT */
		0x23,                    /*      inc hl */
		0x18, 0xf6,              /*      jr one */
		0x18, 0xfe,              /* end: jr end */
	};
	static uint8_t rom[16384];
	FILE *f;

	memset(rom, 0, sizeof rom);
	memcpy(rom, "AB\x10\x40", 4);    /* a cartridge at 4000, its code at 4010 */
	memcpy(rom + 0x10, code, sizeof code);
	memset(rom + 0x22, 'X', (size_t)n);
	if (!(f = fopen(path, "wb")) || fwrite(rom, 1, sizeof rom, f) != sizeof rom || fclose(f)) {
		perror(path);
		exit(1);
	}
}

/* `file` with `sys` as Bios/, in a process of its own, as each game has:
 * the ink on its last frame, or -1 when the core refuses it */
static int play(const char *so, const char *sys, const char *file)
{
	int p[2], st, ink = -2;
	pid_t pid;

	if (pipe(p) || (pid = fork()) < 0) { perror("fork"); exit(1); }
	if (!pid) {
		void *h = dlopen(so, RTLD_NOW);
		struct retro_game_info g = { .path = file };
		static uint8_t data[16384];
		FILE *f = fopen(file, "rb");
		int i;

#define SYM(name) ((__typeof__(&name))dlsym(h, #name))
		if (!h || !f) { fprintf(stderr, "%s: %s\n", so, h ? "no file" : dlerror()); _exit(1); }
		g.size = fread(data, 1, sizeof data, f);
		g.data = data;
		g_sys = sys;
		SYM(retro_set_environment)(env);
		SYM(retro_set_video_refresh)(video);
		SYM(retro_set_audio_sample)(sample);
		SYM(retro_set_audio_sample_batch)(batch);
		SYM(retro_set_input_poll)(poll);
		SYM(retro_set_input_state)(state);
		SYM(retro_init)();
		if (!SYM(retro_load_game)(&g)) g_ink = -1;
		for (i = 0; i < FRAMES && g_ink >= 0; i++) SYM(retro_run)();
		_exit(write(p[1], &g_ink, sizeof g_ink) != sizeof g_ink);
	}
	close(p[1]);
	if (read(p[0], &ink, sizeof ink) != sizeof ink) ink = -2;
	close(p[0]);
	waitpid(pid, &st, 0);
	return ink;
}

int main(int argc, char **argv)
{
	char ten[600], twenty[600], disk[600];
	int fails = 0, a, b;

	if (argc != 5) { fprintf(stderr, "usage: msx-bios-check CORE EMPTY BIOS DIR\n"); return 2; }
	snprintf(ten, sizeof ten, "%s/ten.rom", argv[4]);
	snprintf(twenty, sizeof twenty, "%s/twenty.rom", argv[4]);
	snprintf(disk, sizeof disk, "%s/ten.dsk", argv[4]);
	cartridge(ten, 10);
	cartridge(twenty, 20);
	cartridge(disk, 10);

#define CK(ok, ...) (printf("  %s ", (ok) ? "ok  " : "FAIL"), printf(__VA_ARGS__), putchar('\n'), fails += !(ok))
	a = play(argv[1], argv[2], ten);
	CK(a == -1, "with nothing in Bios/ the core refuses the cartridge (%d)", a);
	a = play(argv[1], argv[3], ten);
	b = play(argv[1], argv[3], twenty);
	CK(a > 0 && b == 2 * a, "with ZyperOS's files alone it starts and prints: 10 letters are %d pixels, 20 are %d", a, b);
	a = play(argv[1], argv[3], disk);
	CK(a == -1, "a disk is still refused, so the shelf asks for a real machine (%d)", a);
	return fails != 0;
}
