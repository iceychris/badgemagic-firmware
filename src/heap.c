#include <errno.h>
#include <stddef.h>
#include <stdint.h>

// The stack grows down towards the heap. The C library's own heap growth
// never refuses a request, so a too large malloc() would run into the stack.
#define STACK_RESERVE (2048)

void *_sbrk(ptrdiff_t incr)
{
	extern char _ebss[];
	extern char _eusrstack[];
	static char *heap_end = _ebss;
	char *limit = (char *)((uintptr_t)_eusrstack - STACK_RESERVE);

	if (incr > 0 && (heap_end > limit || incr > limit - heap_end)) {
		errno = ENOMEM;
		return (void *)-1;
	}

	char *prev = heap_end;
	heap_end += incr;
	return prev;
}
