#ifndef __WASM_PROGRAMS_H__
#define __WASM_PROGRAMS_H__

#include <stdint.h>

typedef struct {
	const char *name;
	const uint8_t *wasm;
	uint32_t len;
} program_t;

// Animations built into the image: two examples, then modules that misbehave
extern const program_t programs[];
extern const int programs_count;

#endif /* __WASM_PROGRAMS_H__ */
