#ifndef __WASM_ARENA_H__
#define __WASM_ARENA_H__

#include <stddef.h>
#include <stdint.h>

// All memory of the WebAssembly runtime: a fixed block, so a module can never
// take RAM from the rest of the firmware, and one that is thrown away as a
// whole instead of being freed piece by piece.
#ifndef ARENA_BYTES
#define ARENA_BYTES 3072
#endif

void arena_reset(void);
uint32_t arena_peak(void); // most bytes in use since the last reset

// The allocator the runtime is compiled against, in place of the C library's.
// They never return NULL: when the arena is full they call arena_exhausted().
void *arena_calloc(size_t n, size_t size);
void *arena_realloc(void *p, size_t size);
void arena_free(void *p);
void *arena_compact_last(void *p);

// Provided by the user of the arena. Must not return.
void arena_exhausted(void);

#endif /* __WASM_ARENA_H__ */
