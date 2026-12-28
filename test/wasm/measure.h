#ifndef __MEASURE_H__
#define __MEASURE_H__

#include <stdint.h>

// Resource accounting, only real in the RV32 build that runs under QEMU
#ifdef __riscv
void measure_start(void);
uint32_t measure_heap(void);         // heap high-water mark in bytes
uint32_t measure_stack(void);        // deepest stack use in bytes
uint32_t measure_instructions(void); // instructions executed so far
#else
static inline void measure_start(void) {}
static inline uint32_t measure_heap(void) { return 0; }
static inline uint32_t measure_stack(void) { return 0; }
static inline uint32_t measure_instructions(void) { return 0; }
#endif

#endif /* __MEASURE_H__ */
