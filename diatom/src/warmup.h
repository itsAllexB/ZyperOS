/* How long a game's warmup goes on (run_session_inner).
 *
 * A GPU core's state goes in after the warmup, whose calls are the core's
 * boot. Three are enough for a core that boots inside them. PPSSPP loads the
 * game on a thread of its own, and its calls return at once until that is
 * done: when three came back in 0.1 ms, the boot ended after the state was
 * given, inside the frame loop. The game then ran where a frame left undrawn
 * saved the core almost nothing (33.2 ms for it and the drawn one after it,
 * against 28.3), so frameskip=late never caught up and left out two frames
 * in five for the whole game: Tekken 6 drew 35 frames a second on the Pixel
 * 2 where the same start with its boot in the warmup drew 54 (2026-12-21,
 * every one of 14 starts by which side the boot ended).
 *
 * So a Vulkan core, which presents its first frame only once it has booted,
 * is called until it does. The wait is the boot's, which the first frame
 * paid before; it ends at WARMUP_BOOT_MAX_US for a core that draws nothing. */
#ifndef DIATOM_WARMUP_H
#define DIATOM_WARMUP_H

#include <stdbool.h>
#include <stdint.h>

#define WARMUP_FRAMES       3
#define WARMUP_BOOT_MAX_US  5000000u
#define WARMUP_BOOT_POLL_US 2000      /* between the calls past the first three */

/* Whether the warmup runs the core once more: `ran` calls so far, over
 * `us`; `booting`, a Vulkan core that has drawn no frame yet. */
static inline bool warmup_more(int ran, uint64_t us, bool booting)
{
	if (ran < WARMUP_FRAMES) return true;
	return booting && us < WARMUP_BOOT_MAX_US;
}

#endif
