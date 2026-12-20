/* SPDX-License-Identifier: GPL-3.0-only */
/* Diatom's TrimUI Smart Pro S port: the GKD Pixel 2's (port/pixel2.c), whose
 * KMS, GBM, EGL and GLES path it shares on the A523's sunxi-drm and ARM's
 * Mali-G57 driver, with its own keys and sticks (the launcher's table,
 * ZyperOS's src/device/smartpros_input.h), its jack, no DMC ceiling (its DDR
 * has no devfreq in its kernel), its levels: the launcher's own
 * (src/device/smartpros_levels.h), the same numbers on both sides, as the
 * Pixel 2's file says, and its clocks and sensors (below). Not yet run on a
 * Smart Pro S. */
#define RK_PORT          "smartpros"
#include "../../src/device/smartpros_input.h"
#define RK_KEYS          SMARTPROS_KEYS
#define RK_STICKS        1
#define RK_DMC           0
#define RK_JACK          1

#define RK_LEVELS        1
#define SPK_ATT_TOP      0
#define SPK_ATT_BOTTOM   31
#define HP_ATT_TOP       4
#define HP_ATT_BOTTOM    61
#define RK_GAIN_CTL      "DAC Volume"
#define RK_GAIN_RAW_MAX  63
#define RK_BACKLIGHT     "/sys/class/backlight/backlight0/brightness"
#define RK_BRIGHT_LADDER { 17, 22, 28, 36, 46, 58, 74, 95, 122, 156, 199, 255 }

/* Its power levels on the A523's own clocks (port/port_power.h), steps from
 * its device tree's OPP tables: two clusters of four Cortex-A55, policy 0
 * (408 to 1416 MHz) and policy 4 (408 to 1800, 2160 on the fastest bin), and
 * the Mali-G57, 1800000.gpu (150 to 888 MHz). FULL is each one's top. Below
 * it the ceilings sit where the voltage steps: LIGHT at 1008 MHz a cluster,
 * the big one's top step at its lowest voltage (900 mV), and the GPU at 400
 * MHz; MEDIUM at 1344 MHz a cluster (960 mV on the big one) and the GPU at
 * 648, its top step at its lowest voltage (900 mV). The Pixel 2 at FULL, its
 * A35s at 1296 MHz, runs every light and medium system at full speed; an
 * A55 does more each clock than an A35, so 1008 MHz is more than that. The
 * fast clock holds both clusters at their tops (RK_CPUFREQ2), and the GPU
 * at 888 MHz while a core draws with it. Not measured on a unit: a late
 * frame steps a game up a level (diatom's power_trouble) */
#define RK_CPUFREQ2      "/sys/devices/system/cpu/cpu4/cpufreq/"
#define RK_GPUFREQ       "/sys/class/devfreq/1800000.gpu/"
#define RK_POWER { \
	.clock = { \
		{ DIATOM_CPUFREQ "scaling_max_freq", { NULL, "1344000", "1008000" }, \
		  DIATOM_CPUFREQ "cpuinfo_max_freq" }, \
		{ RK_CPUFREQ2 "scaling_max_freq", { NULL, "1344000", "1008000" }, \
		  RK_CPUFREQ2 "cpuinfo_max_freq" }, \
		{ RK_GPUFREQ "max_freq", { "0", "648000000", "400000000" }, NULL }, \
	}, \
	.n = 3, \
	.gpu_floor = RK_GPUFREQ "min_freq", \
	.gpu_floor_top = "888000000", \
}

/* On-Screen Stats: the big cluster's and the GPU's zones, as its device
 * tree names them, and the AXP2202's battery */
#define RK_HUD_ZONE_A    "cpub_thermal_zone"
#define RK_HUD_ZONE_B    "gpu_thermal_zone"
#define RK_HUD_BATTERY   "/sys/class/power_supply/axp2202-battery/capacity"

/* No Vulkan cores here yet (port/pixel2.c, RK_VULKAN) */
#define RK_VULKAN 0

#include "pixel2.c"
