// Heap and stack accounting for the RV32 run under QEMU
#include <errno.h>
#include <stdint.h>

#include "../measure.h"

extern char _heap_start[], _heap_end[], _stack_bottom[], _stack_top[];

static char *heap_top = _heap_start;
#define STACK_PAINT 0xa5

void *_sbrk(int incr)
{
	if (heap_top + incr > _heap_end) {
		errno = ENOMEM;
		return (void *)-1;
	}
	char *prev = heap_top;
	heap_top += incr;
	return prev;
}

void measure_start(void)
{
	char *sp = __builtin_frame_address(0);
	for (char *p = _stack_bottom; p < sp - 64; p++)
		*p = STACK_PAINT;
}

uint32_t measure_heap(void)
{
	return heap_top - _heap_start;
}

uint32_t measure_stack(void)
{
	char *p = _stack_bottom;
	while (p < _stack_top && *p == STACK_PAINT)
		p++;
	return _stack_top - p;
}

// Needs QEMU's -icount, which makes this the number of executed instructions
uint32_t measure_instructions(void)
{
	uint32_t n;
	__asm__ volatile("csrr %0, minstret" : "=r"(n));
	return n;
}

// QEMU semihosting, the only way out of the emulated machine
static int semihost(int op, const void *arg)
{
	register int a0 __asm__("a0") = op;
	register const void *a1 __asm__("a1") = arg;
	__asm__ volatile(
		".option push\n"
		".option norvc\n"
		".balign 16\n"
		"slli x0, x0, 0x1f\n"
		"ebreak\n"
		"srai x0, x0, 7\n"
		".option pop\n"
		: "+r"(a0) : "r"(a1) : "memory");
	return a0;
}

int _write(int fd, const char *buf, int len)
{
	for (int i = 0; i < len; i++)
		semihost(0x03, &buf[i]); // SYS_WRITEC
	return len;
}

void _exit(int code)
{
	// SYS_EXIT with ADP_Stopped_ApplicationExit, or a failure QEMU reports as 1
	semihost(0x18, (void *)(code ? 0x20023 : 0x20026));
	for (;;);
}
