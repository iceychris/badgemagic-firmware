#include <string.h>

#include "arena.h"

// A block is a header followed by its payload. Blocks lie back to back, so the
// size leads to the next one. The lowest bit of the size marks a used block.
// Pointer-sized header and alignment keep payloads naturally aligned on both
// 32-bit RV32 (where 64-bit accesses split into 32-bit loads/stores) and
// 64-bit hosts.
typedef struct {
	uintptr_t size; // of header and payload
} block_t;

#define USED ((uintptr_t)1)
#define ALIGN_MASK ((uint32_t)sizeof(block_t) - 1u)
#define ALIGN(n) (((n) + ALIGN_MASK) & ~ALIGN_MASK)
#define MIN_SPLIT (2u * (uint32_t)sizeof(block_t))

static union {
	uint64_t aligned;
	uint8_t bytes[ARENA_BYTES];
} arena;
// Everything behind this has never been handed out
static uint32_t top, peak;

static block_t *at(uint32_t offset)
{
	return (block_t *)&arena.bytes[offset];
}

static uint32_t size_of(const block_t *b)
{
	return (uint32_t)(b->size & ~USED);
}

static int is_free(uint32_t offset)
{
	return offset < top && !(at(offset)->size & USED);
}

// Merges the free blocks that follow a block into it
static void absorb_free(uint32_t offset)
{
	block_t *b = at(offset);
	uint32_t next;

	while (is_free(next = offset + size_of(b)))
		b->size += at(next)->size;
	if (next == top && !(b->size & USED))
		top = offset;
}

static void *take(uint32_t offset, uint32_t size)
{
	block_t *b = at(offset);

	if (offset == top) {
		top += size;
	} else if (size_of(b) - size >= MIN_SPLIT) {
		at(offset + size)->size = size_of(b) - size;
	} else {
		size = size_of(b);
	}
	b->size = size | USED;
	if (top > peak)
		peak = top;
	return b + 1;
}

static void *allocate(uint32_t payload)
{
	if (payload > ARENA_BYTES - sizeof(block_t))
		arena_exhausted();

	uint32_t size = sizeof(block_t) + ALIGN(payload);
	uint32_t offset = 0;

	// First fit
	while (offset < top) {
		if (is_free(offset)) {
			absorb_free(offset);
			if (offset == top || size_of(at(offset)) >= size)
				break;
		}
		offset += size_of(at(offset));
	}
	if (offset == top && top + size > ARENA_BYTES)
		arena_exhausted();
	return take(offset, size);
}

void arena_reset(void)
{
	top = peak = 0;
}

uint32_t arena_peak(void)
{
	return peak;
}

void *arena_calloc(size_t n, size_t size)
{
	if (size && n > ARENA_BYTES / size)
		arena_exhausted();

	void *p = allocate(n * size);

	return memset(p, 0, n * size);
}

void arena_free(void *p)
{
	if (!p)
		return;

	block_t *b = (block_t *)p - 1;
	uint32_t offset = (uint32_t)((uint8_t *)b - arena.bytes);

	b->size &= ~USED;
	absorb_free(offset);
}

void *arena_realloc(void *p, size_t size)
{
	if (!p)
		return allocate(size);
	if (size > ARENA_BYTES - sizeof(block_t))
		arena_exhausted();

	block_t *b = (block_t *)p - 1;
	uint32_t offset = (uint32_t)((uint8_t *)b - arena.bytes);
	uint32_t cur = size_of(b);
	uint32_t want = sizeof(block_t) + ALIGN(size);

	if (want <= cur) {
		if (offset + cur == top) {
			b->size = want | USED;
			top = offset + want;
		} else if (cur - want >= MIN_SPLIT) {
			b->size = want | USED;
			at(offset + want)->size = cur - want;
			absorb_free(offset + want);
		}
		return p;
	}

	// Grow in place across any free blocks that follow, or at the top
	uint32_t total = cur;
	uint32_t next;
	while (is_free(next = offset + total))
		total += size_of(at(next));
	if (offset + total == top) {
		if (offset + want > ARENA_BYTES)
			arena_exhausted();
		b->size = want | USED;
		top = offset + want;
		if (top > peak)
			peak = top;
		return p;
	}
	if (total >= want) {
		b->size = total;
		return take(offset, want);
	}

	void *q = allocate(size);
	memcpy(q, p, cur - sizeof(block_t));
	arena_free(p);
	return q;
}

// Slides the last block down over any free blocks immediately before it
void *arena_compact_last(void *p)
{
	if (!p)
		return p;

	block_t *b = (block_t *)p - 1;
	uint32_t target = (uint32_t)((uint8_t *)b - arena.bytes);
	uint32_t cur = size_of(b);
	if (target + cur != top)
		return p;

	uint32_t offset = 0, free_start = target;
	while (offset < target) {
		if (is_free(offset)) {
			absorb_free(offset);
			if (offset + size_of(at(offset)) == target) {
				free_start = offset;
				break;
			}
		}
		offset += size_of(at(offset));
	}
	if (free_start == target)
		return p;

	memmove(at(free_start) + 1, p, cur - sizeof(block_t));
	at(free_start)->size = cur | USED;
	top = free_start + cur;
	return at(free_start) + 1;
}
