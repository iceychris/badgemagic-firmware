#include <errno.h>
#include <stddef.h>
#include <stdint.h>

#include "heap.h"

// The stack grows down towards the heap. The C library's own heap growth
// never refuses a request, so a too large malloc() would run into the stack.
// A WebAssembly frame on top of a radio interrupt was seen to use 2.3 KB.
#define STACK_RESERVE (3072)
#define PAINT 0xa5

extern char _ebss[], _eusrstack[];

static char *heap_end = _ebss;

void *_sbrk(ptrdiff_t incr)
{
	char *limit = (char *)((uintptr_t)_eusrstack - STACK_RESERVE);

	if (incr > 0 && (heap_end > limit || incr > limit - heap_end)) {
		errno = ENOMEM;
		return (void *)-1;
	}

	char *prev = heap_end;
	heap_end += incr;
	return prev;
}

void ram_paint(void)
{
	char *sp = __builtin_frame_address(0);
	for (char *p = heap_end; p < sp - 64; p++)
		*p = PAINT;
}

uint32_t ram_headroom(void)
{
	char *p = heap_end;
	while (p < _eusrstack && *p == PAINT)
		p++;
	return p - heap_end;
}
