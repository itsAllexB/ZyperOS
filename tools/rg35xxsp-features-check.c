/* SPDX-License-Identifier: GPL-3.0-only */
/* The RG35XX SP's own numbers and files, where they can be held on a build
 * machine: the default brightness against the design's 10% ceiling, the
 * H616 codec's control and its window, the headphone switch deleted from its
 * codec node, its battery's charge current, its own asound.conf, and the
 * packages its audio and Wi-Fi need named in its board config.
 *
 * The launcher's codec route is checked on its PREPROCESSED source, not its
 * text: Makefile's check-rg35xxsp-features passes
 * build-native/rg35xxsp-features-launcher.i (src/device/rg35xxsp.c with the
 * device's defines), so a comment or a dead
 * #if cannot satisfy the check. The Diatom half is the same idea in
 * tools/diatom-ports-check.py, run by check-diatom-ports.
 *
 * Plain C, no SDL, no device: the unit proves the numbers sound and feel
 * right; this proves the tree carries this board's and not the Pixel 2's.
 *
 *     rg35xxsp-features-check LAUNCHER_I PROFILE_I REPO_ROOT
 *
 * Absolute paths, so the binary runs from any working directory. */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/device/rg35xxsp_levels.h"

static int fails, checks;

static void ck(int cond, const char *what)
{
	checks++;
	if (!cond) { printf("  FAIL %s\n", what); fails++; }
}

/* The whole file at an absolute path, or NULL with `what` failed. */
static char *slurp(const char *path, const char *what)
{
	char *buf;
	size_t n, cap = 65536;
	FILE *f = fopen(path, "r");

	if (!f) {
		printf("  FAIL %s (%s: %s)\n", what, path, strerror(errno));
		checks++;
		fails++;
		return NULL;
	}
	buf = malloc(cap);
	if (!buf) { fclose(f); return NULL; }
	n = 0;
	for (;;) {
		size_t got;

		if (n + 1 >= cap) {
			char *bigger = realloc(buf, cap * 2);

			if (!bigger) { free(buf); fclose(f); return NULL; }
			buf = bigger;
			cap *= 2;
		}
		got = fread(buf + n, 1, cap - n - 1, f);
		n += got;
		if (got == 0) break;
	}
	fclose(f);
	buf[n] = '\0';
	return buf;
}

static void contains(const char *text, const char *needle, const char *what)
{
	ck(text && strstr(text, needle) != NULL, what);
}

/* A file in the repository, named relative to its root. */
static void has_file(const char *root, const char *rel, const char *needle, const char *what)
{
	char path[4096];
	char *text;

	snprintf(path, sizeof path, "%s/%s", root, rel);
	text = slurp(path, what);
	if (text) {
		contains(text, needle, what);
		free(text);
	}
}

int main(int argc, char **argv)
{
	static const int ladder[] = RG35XXSP_BRIGHT_LADDER;
	int i, n = (int)(sizeof ladder / sizeof ladder[0]);
	int want8 = RG35XXSP_BRIGHT_TOP * 8 / 100, best = 0;
	const char *launcher_i, *profile_i, *root;
	char *launch, *prof;

	if (argc != 4) {
		fprintf(stderr, "usage: rg35xxsp-features-check LAUNCHER_I PROFILE_I REPO_ROOT\n");
		return 2;
	}
	launcher_i = argv[1];
	profile_i = argv[2];
	root = argv[3];
	launch = slurp(launcher_i, "sp-features: the preprocessed launcher");
	prof = slurp(profile_i, "sp-features: the preprocessed profile");
	if (!launch || !prof) { free(launch); free(prof); return 2; }

	/* Brightness: the default is the rung nearest 8% of 2499, and at most
	 * the design's 10% */
	for (i = 1; i < n; i++)
		if (abs(ladder[i] - want8) < abs(ladder[best] - want8)) best = i;
	ck(n == 12 && ladder[0] == RG35XXSP_BRIGHT_FLOOR &&
	   ladder[n - 1] == RG35XXSP_BRIGHT_TOP,
	   "sp-features: twelve rungs, 88 to 2499");
	ck(RG35XXSP_BRIGHT_DEFAULT == best,
	   "sp-features: the default is the rung nearest 8% of the panel");
	ck(ladder[RG35XXSP_BRIGHT_DEFAULT] * 100 <= RG35XXSP_BRIGHT_TOP * 10,
	   "sp-features: the default is at most 10% of the panel");
	ck(ladder[RG35XXSP_BRIGHT_DEFAULT] == 225,
	   "sp-features: the default is rung 3, 225 of 2499 (9.0%)");

	/* The launcher, as the compiler sees it after the device's defines: the
	 * H616 codec's route. */
	contains(launch, "ctl_write(\"DAC Playback Switch\", 1)",
	         "sp-features: the launcher's route closes the DAC switch");
	contains(launch, "ctl_write(\"Line Out Playback Volume\", 18)",
	         "sp-features: the launcher's route keeps the unit's line out");
	contains(launch, "ctl_write(\"Speaker Switch\", 1)",
	         "sp-features: the launcher's route connects the speaker");

	/* Audio: the H616 codec's own control, the window inside it, the route
	 * switches, the USB control and the conservative headroom */
	ck(!strcmp(RG35XXSP_GAIN_CTL, "DAC Playback Volume"),
	   "sp-features: the level is the H616's DAC Playback Volume");
	ck(RG35XXSP_GAIN_RAW_MAX == 63,
	   "sp-features: the DAC's 0..63 range is the level's top");
	ck(RG35XXSP_SPK_ATT_TOP == 0 && RG35XXSP_SPK_ATT_BOTTOM > 0 &&
	   RG35XXSP_SPK_ATT_BOTTOM <= RG35XXSP_GAIN_RAW_MAX,
	   "sp-features: the speaker window is inside the DAC's range");
	ck(RG35XXSP_DAC_SWITCH_EN == 1,
	   "sp-features: the DAC mixer switch is written on");
	ck(RG35XXSP_LINEOUT_VOL == 18,
	   "sp-features: the line out keeps the unit's -19.5 dB (18), not 0 dB");
	ck(RG35XXSP_LINEOUT_EN == 1 && RG35XXSP_SPEAKER_EN == 1,
	   "sp-features: the line out and speaker switches are on");
	ck(RG35XXSP_VOL_DEFAULT > 0 && RG35XXSP_VOL_DEFAULT <= 20,
	   "sp-features: a new card starts at a middle volume, not silence");
	ck(RG35XXSP_HEADROOM > 0.0f && RG35XXSP_HEADROOM <= 1.0f,
	   "sp-features: the headroom is an attenuation, never a boost");

	/* The files that carry the rest on the image */
	has_file(root, "plastron/buildroot/board/rg35xxsp/rootfs-overlay/etc/asound.conf",
	         "type dmix", "sp-features: the SP has its own asound.conf with dmix");
	has_file(root, "plastron/buildroot/board/rg35xxsp/rootfs-overlay/etc/asound.conf",
	         "hw:0,0", "sp-features: its default mix is the H616 card");
	has_file(root, "plastron/buildroot/board/rg35xxsp/rootfs-overlay/etc/asound.conf",
	         "USB Playback Volume", "sp-features: its USB-C DAC keeps the software volume");
	has_file(root, "plastron/buildroot/board/rg35xxsp/dts/sun50i-h700-anbernic-rg35xxsp-zyperos.dts",
	         "/delete-property/ hp-det-gpios", "sp-features: the codec's headphone switch is deleted");
	has_file(root, "plastron/buildroot/board/rg35xxsp/dts/sun50i-h700-anbernic-rg35xxsp-zyperos.dts",
	         "debounce-interval = <300>",
	         "sp-features: the lid's bounce is debounced in the tree, not in the launcher");
	/* The way out for a tester, and a TV that plays on over a shut lid */
	has_file(root, "sd/rg35xxsp/device.sh",
	         "if [ -e \"$SDCARD/lid-off.txt\" ]; then export ZYPEROS_LID=watch; fi",
	         "sp-features: lid-off.txt on the card turns the lid's sleep off");
	has_file(root, "src/device/rg35xxsp.c", "if (out_tv && lid_closed) return LID_NO_LID;",
	         "sp-features: with the picture on a TV, a shut lid sleeps nothing");
	/* The lid's sleep: the kernel's own, the chip's watchdog stopped for it
	 * (it turned a sleep over 16 s into a restart), and the clock that wakes
	 * it to look at the battery */
	has_file(root, "plastron/buildroot/board/rg35xxsp/patches/linux/series",
	         "0054-watchdog-sunxi-stop-the-watchdog-across-a-system-sleep.patch",
	         "sp-features: the patch that stops the watchdog for a sleep is applied");
	has_file(root, "plastron/buildroot/board/rg35xxsp/patches/linux/0054-watchdog-sunxi-stop-the-watchdog-across-a-system-sleep.patch",
	         ".pm\t\t= pm_sleep_ptr(&sunxi_wdt_pm_ops)",
	         "sp-features: the watchdog's driver has its sleep");
	has_file(root, "plastron/buildroot/board/rg35xxsp/linux-rg35xxsp.config", "CONFIG_SUSPEND=y", "sp-features: the kernel sleeps");
	has_file(root, "plastron/buildroot/board/rg35xxsp/linux-rg35xxsp.config", "CONFIG_RTC_DRV_SUN6I=y",
	         "sp-features: the chip's own clock, whose alarm wakes it");
	/* The node and its property together, so a comment cannot satisfy it */
	has_file(root, "plastron/buildroot/board/rg35xxsp/dts/sun50i-h700-anbernic-rg35xxsp-zyperos.dts",
	         "\n&battery {\n\tconstant-charge-current-max-microamp = <1472000>;\n",
	         "sp-features: the battery charges at the board's own 1.472 A, not the chip's reset 1.024 A");
	has_file(root, "plastron/buildroot/board/rg35xxsp/rg35xxsp.config",
	         "BR2_PACKAGE_HOSTAPD=y", "sp-features: the board config carries hostapd");
	has_file(root, "plastron/buildroot/board/rg35xxsp/rg35xxsp.config",
	         "BR2_PACKAGE_WPA_SUPPLICANT=y", "sp-features: the board config carries wpa_supplicant");
	has_file(root, "plastron/buildroot/board/rg35xxsp/rg35xxsp.config",
	         "BR2_PACKAGE_ALSA_LIB=y", "sp-features: the board config carries alsa-lib");
	has_file(root, "plastron/buildroot/board/rg35xxsp/rg35xxsp.config",
	         "BR2_PACKAGE_DROPBEAR=y", "sp-features: the board config carries dropbear");

	free(launch);
	free(prof);
	if (fails) {
		printf("sp-features: %d of %d checks failed\n", fails, checks);
		return 1;
	}
	printf("sp-features: %d checks passed\n", checks);
	return 0;
}
