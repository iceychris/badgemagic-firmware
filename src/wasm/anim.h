#ifndef __WASM_ANIM_H__
#define __WASM_ANIM_H__

#include <stdint.h>

#define ANIM_COLS 44
#define ANIM_ROWS 11

typedef enum {
	ANIM_OK = 0,
	ANIM_REJECTED,    // malformed, invalid, too big or not matching the host API
	ANIM_TRAPPED,     // unreachable, division by zero, stack overflow, ...
	ANIM_OUT_OF_FUEL, // a frame did not finish within its instruction budget
} anim_status_t;

// The module bytes are used in place and must stay valid until anim_unload()
anim_status_t anim_load(const uint8_t *wasm, uint32_t len);
void anim_unload(void);

// Draws one frame into next (one uint16 per column, bit n = row n). prev is what
// the module reads back through badge.get. Any status other than ANIM_OK unloads
// the module and leaves next undefined.
anim_status_t anim_frame(uint32_t t_ms, const uint16_t *prev, uint16_t *next);

// Fuel the last frame used, in wasm3 gas
uint32_t anim_last_fuel(void);

// Most RAM the loaded module has needed so far, in bytes
uint32_t anim_memory_used(void);

#endif /* __WASM_ANIM_H__ */
