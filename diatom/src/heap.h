/* A game's freed memory goes back to the system when the game ends.
 *
 * A core's buffers, a state's, a rewind's and a frame's are many blocks from
 * the process heap, and glibc keeps the pages of what is freed: the heap
 * shrinks only past its top, and anything the frontend allocated later sits
 * above the rest. Diatom is resident, so those pages stayed in its resident
 * set after the game and the next game, a port or the launcher had that much
 * less free RAM on a handheld that has little (test/heaptrim.py measures it:
 * a 96 MB game left 96 MB held).
 *
 * Every image's libc is glibc (plastron's Buildroot configs), whose own
 * mechanism for it is malloc_trim: it returns the free pages inside the heap
 * to the kernel, not only its top. Called once, after the game is unloaded
 * and EXIT sent, with Diatom idle. A libc without it (the desktop build on
 * another system) has nothing to give back and this does nothing.
 */
#ifndef DIATOM_HEAP_H
#define DIATOM_HEAP_H

#ifdef __GLIBC__
#include <malloc.h>
static inline void diatom_heap_release(void) { malloc_trim(0); }
/* And a large block stays a mapping of its own, game after game: glibc maps
 * a block of 128 KiB or more by itself and gives it back as it is freed, but
 * raises that line to the size of each such block freed (up to 32 MiB). In
 * a resident Diatom, after the first game, the cores' large buffers then
 * came from the heap's arenas, one per thread that asked, and what the PSP's
 * threads freed there on Vulkan stayed in the resident set: about 10 MB more
 * each start on the R36S (169 to 377 MB over 20 starts of the same game),
 * which malloc_trim above did not give back. Setting the line holds it, at
 * glibc's own 128 KiB: 12 more starts then held 1.3 MB more than the first,
 * and the game ran as fast (test/heappolicy_test.c). Once, at Diatom's start. */
static inline void diatom_heap_policy(void) { mallopt(M_MMAP_THRESHOLD, 128 * 1024); }
#else
static inline void diatom_heap_release(void) {}
static inline void diatom_heap_policy(void) {}
#endif

#endif
