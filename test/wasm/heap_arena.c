#include <stdlib.h>

#include "arena.h"
#include "heap_arena.h"

int heap_arena_allocations, heap_arena_fail_at = -1;

static void check(size_t size)
{
	if (heap_arena_allocations++ == heap_arena_fail_at || size > ARENA_BYTES)
		arena_exhausted();
}

void *arena_calloc(size_t n, size_t size)
{
	check(n * size);
	return calloc(n, size);
}

void *arena_realloc(void *p, size_t size)
{
	check(size);
	return realloc(p, size);
}

void arena_free(void *p)
{
	free(p);
}

void *arena_compact_last(void *p)
{
	return p;
}

void arena_reset(void)
{
}

uint32_t arena_peak(void)
{
	return 0;
}
