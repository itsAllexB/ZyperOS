/* A large block freed does not move the heap's line for its own mapping
 * (src/heap.h, diatom_heap_policy).
 *
 * glibc gives a block of 128 KiB or more a mapping of its own, and when one
 * is freed it raises that line to the freed block's size (up to 32 MiB). A
 * resident Diatom runs game after game: after the first, a core's large
 * buffers came from the heap's arenas instead, and the PSP's on Vulkan, made
 * by threads of its own, stayed in them after each game, about 10 MB more
 * held each start on the R36S (169 to 377 MB over 20 starts, 2026-12-21),
 * which malloc_trim did not give back. With the line held, each large block
 * is a mapping again and goes back to the system as it is freed.
 *
 * Run without sanitizers: they replace malloc. SKIPS on a libc that is not
 * glibc (the desktop build on another system). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "heap.h"

#ifdef __GLIBC__
#include <malloc.h>

int main(void)
{
	const size_t big = 8u << 20, next = 4u << 20;
	struct mallinfo2 before, after;
	void *a, *b;
	int fails = 0;

	diatom_heap_policy();
	a = malloc(big);
	if (!a) return 1;
	memset(a, 1, big);
	free(a);
	before = mallinfo2();
	b = malloc(next);
	if (!b) return 1;
	memset(b, 2, next);
	after = mallinfo2();
	if (after.hblks == before.hblks + 1 && after.hblkhd >= before.hblkhd + next) {
		printf("  ok   a 4 MiB block after an 8 MiB one freed has a mapping of its own\n");
	} else {
		printf("  FAIL a 4 MiB block after an 8 MiB one freed came from the arena "
		       "(mappings %zu -> %zu, arena %zu -> %zu bytes)\n",
		       before.hblks, after.hblks, before.arena, after.arena);
		fails++;
	}
	free(b);
	return fails ? 1 : 0;
}
#else
int main(void)
{
	printf("skipped: the mapping line is glibc's\n");
	return 0;
}
#endif
