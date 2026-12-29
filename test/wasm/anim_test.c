// Runs the built-in programs through the same glue the firmware uses
#include <stdio.h>
#include <string.h>

#include "anim.h"
#include "measure.h"
#include "programs.h"

static const char *status_names[] = { "ok", "rejected", "trapped", "out of fuel" };

static void print_frame(const uint16_t *fb)
{
	for (int y = 0; y < ANIM_ROWS; y++) {
		for (int x = 0; x < ANIM_COLS; x++)
			putchar((fb[x] >> y) & 1 ? '#' : '.');
		putchar('\n');
	}
}

static const program_t *find(const char *name)
{
	for (int i = 0; i < programs_count; i++)
		if (!strcmp(programs[i].name, name))
			return &programs[i];
	return NULL;
}

// Runs frames until the first failure, returns the status of the last one.
// Fuel and instructions are the most expensive frame, memory is what the
// runtime took from its arena, heap (libc) and stack are the high-water marks
// since the test started.
static anim_status_t run_module(const char *name, const uint8_t *wasm, uint32_t len,
				int frames, int show)
{
	static uint16_t a[ANIM_COLS], b[ANIM_COLS];
	uint16_t *front = a, *back = b;

	memset(a, 0, sizeof(a));
	anim_status_t status = anim_load(wasm, len);
	uint32_t max_fuel = 0, max_instructions = 0, memory = anim_memory_used();
	for (int i = 0; status == ANIM_OK && i < frames; i++) {
		uint32_t before = measure_instructions();
		status = anim_frame(i * 50, front, back);
		uint32_t instructions = measure_instructions() - before;
		if (anim_last_fuel() > max_fuel)
			max_fuel = anim_last_fuel();
		if (instructions > max_instructions)
			max_instructions = instructions;
		if (status == ANIM_OK)
			memory = anim_memory_used();
		if (status == ANIM_OK) {
			uint16_t *t = front; front = back; back = t;
		}
	}
	printf("%-18s %4u bytes  %-11s fuel %6u  instructions %8u  memory %5u  heap %5u  stack %4u\n",
				name, (unsigned)len, status_names[status], (unsigned)max_fuel,
				(unsigned)max_instructions, (unsigned)memory, (unsigned)measure_heap(),
				(unsigned)measure_stack());
	if (show)
		print_frame(front);
	return status;
}

static anim_status_t run(const char *name, int frames, int show)
{
	const program_t *p = find(name);

	return run_module(name, p->wasm, p->len, frames, show);
}

// A module whose only function is frame(i32) with the given body. The text
// tools refuse to assemble the two below, so they are put together here.
static uint32_t module_with_body(uint8_t *out, const uint8_t *body, uint32_t len)
{
	static const uint8_t head[] = {
		0x00, 0x61, 0x73, 0x6d, 0x01, 0x00, 0x00, 0x00,
		0x01, 0x05, 0x01, 0x60, 0x01, 0x7f, 0x00,             // type (i32) -> ()
		0x03, 0x02, 0x01, 0x00,                               // one function
		0x07, 0x09, 0x01, 0x05, 'f', 'r', 'a', 'm', 'e', 0x00, 0x00,
	};
	uint8_t *p = out;

	memcpy(p, head, sizeof(head));
	p += sizeof(head);
	// Code section: sizes as two byte LEB128, then one body
	*p++ = 0x0a;
	*p++ = ((len + 3) & 0x7f) | 0x80;
	*p++ = (len + 3) >> 7;
	*p++ = 0x01;
	*p++ = (len & 0x7f) | 0x80;
	*p++ = len >> 7;
	memcpy(p, body, len);
	return p + len - out;
}

// 200 blocks inside each other: validating and compiling must not recurse
// through the stack
static anim_status_t run_nesting(void)
{
	enum { DEPTH = 200 };
	uint8_t body[1 + 3 * DEPTH + 1], wasm[64 + sizeof(body)], *p = body;

	*p++ = 0x00; // no locals
	for (int i = 0; i < DEPTH; i++) {
		*p++ = 0x02; // block
		*p++ = 0x40;
	}
	memset(p, 0x0b, DEPTH + 1); // end
	return run_module("hostile_nesting", wasm, module_with_body(wasm, body, sizeof(body)), 3, 0);
}

// A function with a million 64 bit locals, more than any stack here holds
static anim_status_t run_locals(void)
{
	static const uint8_t body[] = { 0x01, 0xc0, 0x84, 0x3d, 0x7e, 0x0b };
	uint8_t wasm[64 + sizeof(body)];

	return run_module("hostile_locals", wasm, module_with_body(wasm, body, sizeof(body)), 3, 0);
}

int main(void)
{
	int failed = 0;

	setvbuf(stdout, NULL, _IONBF, 0);
	measure_start();

#ifdef ONLY_PROGRAM
	// For measuring what a single program costs
	return run(ONLY_PROGRAM, 40, 0) != ANIM_OK;
#endif

	failed |= run("ripple", 40, 1) != ANIM_OK;
	failed |= run("life", 40, 1) != ANIM_OK;
	failed |= run("rain", 40, 1) != ANIM_OK;
	failed |= run("rooftops", 40, 1) != ANIM_OK;
	failed |= run("hostile_loop", 3, 0) != ANIM_OUT_OF_FUEL;
	failed |= run("hostile_trap", 3, 0) != ANIM_TRAPPED;
	failed |= run("hostile_recursion", 3, 0) != ANIM_TRAPPED;
	failed |= run("hostile_memory", 3, 0) != ANIM_REJECTED;
	failed |= run_nesting() != ANIM_REJECTED;
	failed |= run_locals() != ANIM_REJECTED;
	failed |= run("hostile_malformed", 3, 0) != ANIM_REJECTED;
	// The runtime has to be usable again after every kind of failure
	failed |= run("ripple", 3, 0) != ANIM_OK;

	puts(failed ? "FAILED" : "PASSED");
	return failed;
}
