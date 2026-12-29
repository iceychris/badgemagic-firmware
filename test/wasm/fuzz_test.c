// Feeds the runtime damaged copies of the built-in programs: a few bytes
// changed, or cut short. Whatever comes out, it must not crash, hang or touch
// memory it does not own. Host only, built with the sanitizers.
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "anim.h"
#include "programs.h"

#ifndef ROUNDS
#define ROUNDS 20000
#endif
#define FRAMES 3
#define HANG_SECONDS 10
#define MAX_LEN 1024

static uint32_t seed = 1;
static const char *current;
static int round_nr;

static uint32_t next_random(void)
{
	seed ^= seed << 13;
	seed ^= seed >> 17;
	seed ^= seed << 5;
	return seed;
}

static void on_hang(int sig)
{
	printf("%s: round %d hangs\n", current, round_nr);
	_exit(1);
}

static uint32_t damage(uint8_t *wasm, uint32_t len)
{
	for (uint32_t n = 1 + next_random() % 3; n; n--)
		wasm[next_random() % len] = next_random();
	return next_random() % 8 ? len : 1 + next_random() % len;
}

int main(void)
{
	static uint16_t front[ANIM_COLS], back[ANIM_COLS];
	uint8_t wasm[MAX_LEN];
	int counts[4] = {0};

	signal(SIGALRM, on_hang);
	for (int i = 0; i < programs_count; i++) {
		const program_t *p = &programs[i];

		current = p->name;
		for (round_nr = 0; round_nr < ROUNDS; round_nr++) {
			memcpy(wasm, p->wasm, p->len);
			uint32_t len = damage(wasm, p->len);

			alarm(HANG_SECONDS);
			anim_status_t status = anim_load(wasm, len);
			for (int f = 0; status == ANIM_OK && f < FRAMES; f++)
				status = anim_frame(f * 100, front, back);
			anim_unload();
			counts[status]++;
		}
	}
	alarm(0);

	// None of it may have left the runtime in a state that rejects a good module
	int usable = anim_load(programs[0].wasm, programs[0].len) == ANIM_OK
		&& anim_frame(0, front, back) == ANIM_OK;

	printf("%d damaged modules: %d ran, %d rejected, %d trapped, %d out of fuel\n",
				programs_count * ROUNDS, counts[ANIM_OK], counts[ANIM_REJECTED],
				counts[ANIM_TRAPPED], counts[ANIM_OUT_OF_FUEL]);
	puts(usable ? "PASSED" : "FAILED");
	return !usable;
}
