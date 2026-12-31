#include <string.h>

#include "CH58x_common.h"
#include "CH58xBLE_LIB.h"

#include "font.h"
#include "heap.h"
#include "leddrv.h"
#include "player.h"
#include "power.h"
#include "program.h"
#include "wasm/anim.h"
#include "wasm/programs.h"

#define NEXT_FRAME          (1 << 0)
#define FRAME_T             (50) // mS
#define STREAM_TIMEOUT      MS1_TO_SYSTEM_TIME(2000)

// With WASM_DEMO the badge walks through all programs unattended and shows
// what each one cost: its status and slowest frame, then the RAM headroom.
// Every round starts with a card a camera can find the display by: all LEDs,
// none, four markers, then the one marker next to row 0, column 0.
#define DEMO_PROGRAM_T      MS1_TO_SYSTEM_TIME(8000)
#define DEMO_REPORT_T       MS1_TO_SYSTEM_TIME(2000)
#define DEMO_CARD_STEP_T    MS1_TO_SYSTEM_TIME(2000)
#define DEMO_MARKER_INSET   (2)
// A fault resets the badge. Starting late leaves time after every boot to
// replace a build whose programs crash it.
#define DEMO_BOOT_GRACE      MS1_TO_SYSTEM_TIME(30000)

#ifdef WASM_DEMO
#define CARD                (programs_count) // comes after the last program
#define ROUND               (programs_count + 1)
#define FIRST               CARD
#else
#define CARD                (-1)
#define ROUND               (programs_count)
#define FIRST               (0)
#endif

// The program received over Bluetooth, which follows the built-in ones
#define UPLOADED            (0xfe)
// Frames it has to draw before it may start by itself, 30 s at full speed
#define PROVEN_FRAMES       (600)

// More than fits the display, which shows the first 7 characters
#define TEXT_LEN            (15)

extern volatile uint16_t fb[LED_COLS];

static tmosTaskID taskid = INVALID_TASK_ID;

static volatile uint8_t requested;
static uint8_t current = 0xff;
static int playing, streaming;
static volatile uint8_t held;
static uint32_t started, stream_seen;
static anim_status_t status;
// The slowest frame of the current program, in cycles of the 32768 Hz clock
static uint32_t slowest_frame;
// Kept in RAM for the button interrupt, which must not read the flash
static volatile uint8_t has_upload;
static uint8_t upload_stage = PROGRAM_WAITING;
static uint16_t good_frames;

static uint32_t ticks_to_ms(uint32_t ticks)
{
	// A tick is 0.625 ms. Split up so the product stays within 32 bits.
	return ticks / 8 * 5 + ticks % 8 * 5 / 8;
}

static void show(const uint16_t *frame)
{
	memcpy((void *)fb, frame, sizeof(fb));
}

static void show_text(const char *s)
{
	uint16_t frame[LED_COLS] = {0};

	for (int col = 0; *s && col + 6 <= LED_COLS; s++, col += 6)
		for (int i = 0; i < 5; i++)
			frame[col + 1 + i] = font5x7[*s - ' '][i] << 2;
	show(frame);
}

static char *append_u32(char *p, char *end, uint32_t v)
{
	char digits[10];
	int n = 0;

	do {
		digits[n++] = '0' + v % 10;
		v /= 10;
	} while (v);
	while (n-- && p < end)
		*p++ = digits[n];
	return p;
}

// "<status> <slowest frame in ms>". A program that failed leaves this on the
// display: still, evenly scanned and telling what happened.
static void show_status(void)
{
	char text[TEXT_LEN + 1];
	char *p = text, *end = text + TEXT_LEN;
	uint32_t tenths = slowest_frame * 625 / 2048; // of a millisecond

	p = append_u32(p, end, (uint32_t)status);
	if (p < end)
		*p++ = ' ';
	p = append_u32(p, end, tenths / 10);
	if (p < end)
		*p++ = '.';
	p = append_u32(p, end, tenths % 10);
	*p = '\0';
	show_text(text);
}

static void stop(void)
{
	playing = 0;
	if (current == UPLOADED)
		upload_stage = PROGRAM_RUNNING + status;
	show_status();
}

static void start(uint8_t index)
{
	const uint8_t *wasm;
	uint32_t len;

	current = index;
	started = TMOS_GetSystemClock();
	slowest_frame = 0;
	good_frames = 0;
	playing = 0;
	if (index == CARD)
		return;
	if (index == UPLOADED) {
		wasm = program_stored(&len);
	} else {
		wasm = programs[index].wasm;
		len = programs[index].len;
	}
	status = wasm ? anim_load(wasm, len) : ANIM_REJECTED;
	playing = status == ANIM_OK;
	if (!playing)
		stop();
}

static void draw_frame(uint32_t now)
{
	uint16_t next[LED_COLS];

	uint32_t before = RTC_GetCycle32k();
	status = anim_frame(ticks_to_ms(now - started), (const uint16_t *)fb, next);
	uint32_t took = RTC_GetCycle32k() - before;
	if (took > slowest_frame)
		slowest_frame = took;

	if (status != ANIM_OK) {
		stop();
		return;
	}
	show(next);
	if (current != UPLOADED)
		return;
	upload_stage = PROGRAM_RUNNING;
	if (good_frames < PROVEN_FRAMES && ++good_frames == PROVEN_FRAMES
	    && !program_proven())
		program_set_proven();
}

#ifdef WASM_DEMO
static void show_card(uint32_t age)
{
	uint16_t frame[LED_COLS] = {0};
	uint16_t top = 1 << DEMO_MARKER_INSET;
	uint16_t bottom = 1 << (LED_ROWS - 1 - DEMO_MARKER_INSET);
	int left = DEMO_MARKER_INSET, right = LED_COLS - 1 - DEMO_MARKER_INSET;

	switch (age / DEMO_CARD_STEP_T) {
	case 0:
		memset(frame, 0xff, sizeof(frame));
		break;
	case 2:
		frame[left] = top | bottom;
		frame[right] = top | bottom;
		break;
	case 3:
		frame[left] = top;
		break;
	case 1:
	case 4:
		break;
	default:
		// Not only step 5: a card that Bluetooth paused wakes up past its end
		player_next_program();
		break;
	}
	show(frame);
}

static void demo(uint32_t now)
{
	char text[TEXT_LEN + 1];
	uint32_t age = now - started;

	if (current == CARD) {
		show_card(age);
		return;
	}
	if (age < DEMO_PROGRAM_T)
		return;
	if (playing) {
		anim_unload();
		stop();
	}
	if (age < DEMO_PROGRAM_T + DEMO_REPORT_T)
		return;
	char *p = text, *end = text + TEXT_LEN;
	*p++ = 'F';
	p = append_u32(p, end, ram_headroom());
	*p = '\0';
	show_text(text);
	if (age >= DEMO_PROGRAM_T + 2 * DEMO_REPORT_T)
		player_next_program();
}
#endif

static void step(void)
{
	uint32_t now = TMOS_GetSystemClock();

	if (streaming && now - stream_seen > STREAM_TIMEOUT)
		streaming = 0;
	if (held || streaming || charging_screen_shown())
		return;
#ifdef WASM_DEMO
	if (now < DEMO_BOOT_GRACE)
		return;
#endif
	if (requested != current)
		start(requested);
#ifdef WASM_DEMO
	demo(now);
#endif
	if (playing)
		draw_frame(now);
}

static uint16_t player_task(tmosTaskID task_id, uint16_t events)
{
	if (events & SYS_EVENT_MSG) {
		uint8 *msg = tmos_msg_receive(taskid);
		if (msg)
			tmos_msg_deallocate(msg);
		return events ^ SYS_EVENT_MSG;
	}

	if (events & NEXT_FRAME) {
		uint32_t period = MS1_TO_SYSTEM_TIME(FRAME_T);
		uint32_t before = TMOS_GetSystemClock();
		step();
		uint32_t took = TMOS_GetSystemClock() - before;
		// Frames running back to back starve the radio and an encrypted
		// link drops, so a slow program gets as much pause as it took
		tmos_start_task(taskid, NEXT_FRAME,
				took * 2 > period ? took : period - took);
		return events ^ NEXT_FRAME;
	}

	return 0;
}

void player_next_program(void)
{
	uint8_t next = requested == UPLOADED ? 0 : requested + 1;

	if (next >= ROUND)
		next = has_upload ? UPLOADED : 0;
	requested = next;
}

void player_program_changed(void)
{
	if (current == UPLOADED) {
		// Its bytes are about to be erased
		anim_unload();
		playing = 0;
		current = 0xff;
	}
	has_upload = program_stored(NULL) != NULL;
	upload_stage = PROGRAM_WAITING;
	if (has_upload) {
		requested = UPLOADED;
		// Runs it now, so that the sender learns what became of it
		streaming = 0;
	} else if (requested == UPLOADED) {
		requested = FIRST;
	}
}

uint8_t player_program_stage(void)
{
	return upload_stage;
}

void player_yield_to_stream(void)
{
	streaming = 1;
	stream_seen = TMOS_GetSystemClock();
}

void player_hold(int on)
{
	held = on;
	if (!on)
		player_yield_to_stream();
}

void player_init(void)
{
	has_upload = program_stored(NULL) != NULL;
	requested = has_upload && program_proven() ? UPLOADED : FIRST;
	taskid = TMOS_ProcessEventRegister(player_task);
	tmos_start_task(taskid, NEXT_FRAME, MS1_TO_SYSTEM_TIME(FRAME_T));
}
