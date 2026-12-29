// Loads and runs every built-in program once per allocation the runtime makes,
// with the memory running out at exactly that allocation. That has to end in a
// clean rejection at any point, never in a crash or a hang. Host only, meant
// to be built with the address and undefined behaviour sanitizers.
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

#include "anim.h"
#include "heap_arena.h"
#include "programs.h"

#define FRAMES 5
#define HANG_SECONDS 5

static anim_status_t completed;

static void play(const program_t *p)
{
	static uint16_t front[ANIM_COLS], back[ANIM_COLS];

	heap_arena_allocations = 0;
	completed = 0;
	anim_status_t status = anim_load(p->wasm, p->len);
	for (int i = 0; status == ANIM_OK && i < FRAMES; i++)
		status = anim_frame(i * 200, front, back);
	completed = status;
	anim_unload();
}

// In a child process, so one broken case does not hide the next
static int survives(const program_t *p, int failing)
{
	int state;
	pid_t pid = fork();

	if (pid == 0) {
		heap_arena_fail_at = failing;
		alarm(HANG_SECONDS);
		play(p);
		// Running out of memory has to show as a rejection
		_exit(heap_arena_allocations > failing && completed != ANIM_REJECTED);
	}
	waitpid(pid, &state, 0);
	return state == 0;
}

int main(void)
{
	int broken = 0;

	for (int i = 0; i < programs_count; i++) {
		const program_t *p = &programs[i];

		play(p);
		int total = heap_arena_allocations;
		for (int n = 0; n < total; n++) {
			fflush(stdout);
			if (!survives(p, n)) {
				printf("%s: failing allocation %d of %d breaks the runtime\n",
							p->name, n, total);
				broken++;
			}
		}
		printf("%-18s %3d allocations\n", p->name, total);
	}

	puts(broken ? "FAILED" : "PASSED");
	return broken != 0;
}
