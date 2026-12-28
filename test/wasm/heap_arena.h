#ifndef __HEAP_ARENA_H__
#define __HEAP_ARENA_H__

// Stands in for the runtime's arena in host tests: every block comes from the
// C library's heap, so the sanitizer sees each access. Nothing is given back
// on reset, the tests are short lived.

// Number of allocations made so far, and the one at which memory runs out
// (never, if negative)
extern int heap_arena_allocations, heap_arena_fail_at;

#endif /* __HEAP_ARENA_H__ */
