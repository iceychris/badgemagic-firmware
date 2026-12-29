#ifndef __HEAP_H__
#define __HEAP_H__

#include <stdint.h>

// Marks the unused RAM, call before anything else runs
void ram_paint(void);

// Bytes between the heap and the stack that were never touched since ram_paint()
uint32_t ram_headroom(void);

#endif /* __HEAP_H__ */
