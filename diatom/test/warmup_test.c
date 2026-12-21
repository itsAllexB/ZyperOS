/* The warmup's length (src/warmup.h): three calls for a core whose first
 * frames are its boot, and for a Vulkan core as many as its boot takes, so
 * its state goes in after it, and never longer than WARMUP_BOOT_MAX_US. */
#include <stdio.h>

#include "warmup.h"

static int fails;

static void check(const char *name, bool got, bool want)
{
	printf("  %s %s\n", got == want ? "ok  " : "FAIL", name);
	if (got != want) fails++;
}

int main(void)
{
	check("the first call runs", warmup_more(0, 0, false), true);
	check("the third call runs", warmup_more(2, 40000, false), true);
	check("a core that has drawn stops at three", warmup_more(3, 210000, false), false);
	check("one already drawing still gets its three", warmup_more(1, 16000, false), true);

	/* PPSSPP loads the game on a thread of its own: three calls came back
	 * in 0.1 ms with the boot still under way */
	check("a Vulkan core still booting after three goes on", warmup_more(3, 100, true), true);
	check("and after many calls", warmup_more(600, 1300000, true), true);
	check("until its first frame is drawn", warmup_more(54, 616000, false), false);
	check("a boot that never draws ends at the limit",
	      warmup_more(2000, WARMUP_BOOT_MAX_US, true), false);
	check("three calls run even past the limit", warmup_more(2, WARMUP_BOOT_MAX_US + 1, true), true);
	return fails ? 1 : 0;
}
