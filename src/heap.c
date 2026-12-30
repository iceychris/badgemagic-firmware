#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "heap.h"

// The stack grows down towards the heap. A WebAssembly frame on top of a radio
// interrupt was seen to use 2.3 KB, so allocations stop STACK_RESERVE bytes
// below the top of RAM. Replacing newlib's malloc also avoids pulling
// _impure_data and __sf (~400 B of RAM) into both builds.
#define STACK_RESERVE (3072)
#define PAINT 0xa5

typedef struct {
	size_t size; // header + payload; bit 0 marks an allocated block
} block_t;

#define USED       ((size_t)1)
#define ALIGN_MASK ((size_t)sizeof(block_t) - 1u)
#define ALIGN(n)   (((n) + ALIGN_MASK) & ~ALIGN_MASK)
#define MIN_SPLIT  (2u * sizeof(block_t))

extern char _ebss[], _eusrstack[];

static char *heap_end = _ebss;
static char *heap_high = _ebss;

static size_t block_size(const block_t *b)
{
	return b->size & ~USED;
}

static void absorb_free(block_t *b)
{
	for (;;) {
		char *next = (char *)b + block_size(b);
		if (next >= heap_end) {
			if (!(b->size & USED))
				heap_end = (char *)b;
			return;
		}
		block_t *nb = (block_t *)next;
		if (nb->size & USED)
			return;
		b->size += nb->size;
	}
}

void *malloc(size_t payload)
{
	char *limit = (char *)((uintptr_t)_eusrstack - STACK_RESERVE);
	if (payload > (size_t)(limit - _ebss))
		return NULL;

	size_t want = sizeof(block_t) + ALIGN(payload ? payload : 1);
	char *p = _ebss;

	while (p < heap_end) {
		block_t *b = (block_t *)p;
		if (!(b->size & USED)) {
			absorb_free(b);
			if (p == heap_end)
				break;
			size_t cur = block_size(b);
			if (cur >= want) {
				if (cur - want >= MIN_SPLIT) {
					((block_t *)(p + want))->size = cur - want;
					b->size = want | USED;
				} else {
					b->size = cur | USED;
				}
				return b + 1;
			}
		}
		p += block_size(b);
	}

	if (heap_end > limit || want > (size_t)(limit - heap_end))
		return NULL;

	block_t *b = (block_t *)heap_end;
	heap_end += want;
	if (heap_end > heap_high)
		heap_high = heap_end;
	b->size = want | USED;
	return b + 1;
}

void free(void *ptr)
{
	if (!ptr)
		return;
	block_t *b = (block_t *)ptr - 1;
	b->size &= ~USED;
	for (char *p = _ebss; p < heap_end; ) {
		block_t *cur = (block_t *)p;
		if (!(cur->size & USED)) {
			absorb_free(cur);
			if (p == heap_end)
				break;
		}
		p += block_size(cur);
	}
}

void *calloc(size_t n, size_t size)
{
	if (size && n > ((size_t)-1) / size)
		return NULL;
	size_t total = n * size;
	void *p = malloc(total);
	if (p)
		memset(p, 0, total);
	return p;
}

void *realloc(void *ptr, size_t payload)
{
	if (!ptr)
		return malloc(payload);
	if (!payload) {
		free(ptr);
		return NULL;
	}

	block_t *b = (block_t *)ptr - 1;
	size_t old_payload = block_size(b) - sizeof(block_t);
	if (payload <= old_payload)
		return ptr;

	void *q = malloc(payload);
	if (!q)
		return NULL;
	memcpy(q, ptr, old_payload);
	free(ptr);
	return q;
}

void ram_paint(void)
{
	char *sp = __builtin_frame_address(0);
	for (char *p = heap_end; p < sp - 64; p++)
		*p = PAINT;
}

uint32_t ram_headroom(void)
{
	char *p = heap_high;
	while (p < _eusrstack && (unsigned char)*p == PAINT)
		p++;
	return p - heap_high;
}
