/* SPDX-License-Identifier: GPL-3.0-only */
/* The R36S: the GKD Pixel 2's device file (src/device/pixel2.c), whose RK3326,
 * RK817, Panfrost and DRM handover it shares, with what tells the two apart
 * (docs/devices/r36s.md, "The hardware"):
 *
 * - its folder on the card, .userdata/r36s;
 * - its keys and its two sticks, its profile's table (src/device/
 *   r36s_input.h): the A cap BTN_EAST and the B cap BTN_SOUTH (the Pixel 2's
 *   the other way round), FN BTN_MODE, L2 and R2 plain keys (it has no
 *   light that can flash four levels for them), the left stick the d-pad, the right
 *   one its own four, their clicks L3 and R3;
 * - no headphone jack read (RK_JACK 0): the jack's line (gpio2 PC6) reads
 *   high with headphones in and with none, at the start and through plugs in
 *   and out, its interrupt never counted (my R36S-V21 on test.8 and
 *   test.9, 2026-12-01; R36S-V12 read it the same, 2026-11-26), and the
 *   stock firmware reads no jack either. A switch that never moves would
 *   only say "no headphones" with headphones in, so there is none: no
 *   headphones in the status bar, the speaker's volume window. The output
 *   stays held at HP (plastron's board/r36s etc/default/jackswitch), which
 *   plays the speaker and the headphones both (docs/devices/r36s.md,
 *   "Sound");
 * - its charger: the DC port, which its stock device tree watches on a GPIO
 *   of its own (the BSP charger's dc_det_gpio, gpio0 PB3, high with a
 *   charger in) and the RK817's plug-in bit does not follow. plastron's tree
 *   makes that line a gpio-charger, dc-charger, whose online is the cable
 *   (RK_DC_ONLINE): for the status bar's charging, the charging screen and
 *   the power-off onto it (docs/devices/r36s.md, "Charging");
 * - its levels (RK_LEVELS_H, src/device/r36s_levels.h): the volume's windows
 *   for a speaker on the headphone output through an amplifier of its own,
 *   the top where distortion began on my V21; its profile's four boost
 *   cells come from there too.
 *
 * Its panel scans 640x480 as it is seen, so pixel2.c's turn, which follows
 * the panel's mode, is none here. Nothing in this file was run on an R36S
 * yet: the key codes are the device tree's, not measured (evtest on a real
 * one says; docs/devices/r36s.md, "For a tester"). */
#define RK_ID            "r36s"
#define RK_DC_ONLINE     "/sys/class/power_supply/dc-charger/online"
#define RK_LEVELS_H      "r36s_levels.h"
#define RK_JACK          0

#include "pixel2.c"

#include <ctype.h>

/* ---- the OTG port ---------------------------------------------------------
 *
 * A USB host by default, its policy in its profile (r36s_profile.c's
 * usb_port, src/usbport.h's usbport_of), but on a board that boots with
 * zyusbrole=demand (one printed Y3506, board/r36s/boot-prelude.cmd): usbrole
 * keeps that port a device until the player asks for host, as on the
 * BatleXP G350, so its port is that kind (host_demand) and MENU > USB
 * Accessories turns it Off and On. Read once from the kernel's line
 * (ZYPEROS_CMDLINE_FILE in the checks, as plat_profile_boot reads it). */
static bool r36s_port_demand(void)
{
	static int demand = -1;
	static const char word[] = "zyusbrole=demand";
	const char *path = getenv("ZYPEROS_CMDLINE_FILE");
	char line[4096];
	FILE *f;

	if (demand >= 0) return demand;
	demand = 0;
	if ((f = fopen(path ? path : "/proc/cmdline", "r"))) {
		if (fgets(line, sizeof line, f)) {
			const char *p = line;

			while ((p = strstr(p, word))) {
				char after = p[sizeof word - 1];

				if ((p == line || isspace((unsigned char)p[-1])) && (!after || isspace((unsigned char)after))) {
					demand = 1;
					break;
				}
				p += sizeof word - 1;
			}
		}
		fclose(f);
	}
	if (demand) fprintf(stderr, "usb: zyusbrole=demand: the port a host only for USB Accessories\n");
	return demand;
}

const usb_port *plat_usb_port(void)
{
	static usb_port port;
	const usb_port *p = usbport_of(plat_profile());

	if (!r36s_port_demand()) return p;
	port = *p;
	port.host_default = false;
	port.host_demand = true;
	return &port;
}
