// Feeds the upload parser what a sender, a bad link and a hostile sender produce
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "program.h"

enum { BEGIN = 0xD0, ERASE = 0xD1, DATA = 0xE0, PAGE = 256 };

uint8_t fake_store[STORE_PAGES * PAGE] __attribute__((aligned(4)));
#define memory fake_store
static int erases, writes, fail_writes, changes;
static uint8_t stage = PROGRAM_WAITING;

int store_erase(uint32_t page)
{
	if (page % PAGE || page >= sizeof(memory)) {
		printf("erase outside the store or off a page: %u\n", (unsigned)page);
		exit(1);
	}
	memset(memory + page, 0xff, PAGE);
	erases++;
	return 0;
}

int store_write(uint32_t offset, const void *data, uint32_t len)
{
	if (offset > sizeof(memory) || len > sizeof(memory) - offset) {
		printf("write outside the store: %u+%u\n", (unsigned)offset, (unsigned)len);
		exit(1);
	}
	if (fail_writes)
		return 1;
	for (uint32_t i = 0; i < len; i++)
		memory[offset + i] &= ((const uint8_t *)data)[i];
	writes++;
	return 0;
}

void player_program_changed(void)
{
	changes++;
	stage = PROGRAM_WAITING;
}

uint8_t player_program_stage(void)
{
	return stage;
}

static uint32_t crc32(const uint8_t *data, uint32_t len)
{
	uint32_t crc = ~0u;

	while (len--) {
		crc ^= *data++;
		for (int bit = 0; bit < 8; bit++)
			crc = (crc >> 1) ^ (0xEDB88320 & -(crc & 1));
	}
	return ~crc;
}

static uint8_t control(uint8_t op, uint32_t size, uint32_t crc)
{
	uint8_t packet[17] = { op };

	memcpy(packet + 1, &size, 4);
	memcpy(packet + 5, &crc, 4);
	return program_receive(packet);
}

static uint8_t chunk(const uint8_t *program, uint32_t len, uint32_t offset)
{
	uint8_t packet[17] = { DATA | (offset / 16 & 0x1f) };

	memcpy(packet + 1, program + offset, len - offset < 16 ? len - offset : 16);
	return program_receive(packet);
}

static void send(const uint8_t *program, uint32_t len, uint32_t from, uint32_t to)
{
	for (uint32_t offset = from; offset < to && offset < len; offset += 16)
		chunk(program, len, offset);
}

static const char *report(void)
{
	static char text[PROGRAM_REPORT_LEN + 1];

	program_report((uint8_t *)text);
	return text;
}

static int failed;

static void expect(int ok, const char *what)
{
	printf("%-58s %s\n", what, ok ? "ok" : "FAILED");
	failed |= !ok;
}

static void expect_report(const char *wanted, const char *what)
{
	int ok = !strcmp(report(), wanted);

	if (!ok)
		printf("  report is %s, expected %s\n", report(), wanted);
	expect(ok, what);
}

static int stored_is(const uint8_t *program, uint32_t len)
{
	uint32_t stored_len = 0;
	const uint8_t *stored = program_stored(&stored_len);

	return stored && stored_len == len && !memcmp(stored, program, len);
}

int main(void)
{
	static uint8_t program[PROGRAM_MAX_BYTES + 64];
	char wanted[32];

	for (unsigned i = 0; i < sizeof(program); i++)
		program[i] = i * 7 + (i >> 8);
	memset(memory, 0xff, sizeof(memory));

	expect(!program_stored(NULL), "an erased flash holds no program");
	expect_report("P10000000000000", "and reports none");

	// An upload of a length that is no multiple of a chunk
	uint32_t len = 362, crc = crc32(program, len);
	expect(control(BEGIN, len, crc) == SUCCESS, "begin is accepted");
	snprintf(wanted, sizeof(wanted), "P110000%08X", (unsigned)crc);
	expect_report(wanted, "an upload under way is reported");
	send(program, len, 0, 160);
	snprintf(wanted, sizeof(wanted), "P1100A0%08X", (unsigned)crc);
	expect_report(wanted, "with the bytes that arrived");
	expect(!program_stored(NULL), "a truncated upload stores nothing");

	// A chunk is lost: the following ones must not land in its place
	send(program, len, 176, len);
	expect_report(wanted, "chunks after a lost one are skipped");
	chunk(program, len, 144);
	expect_report(wanted, "a repeated chunk is skipped");
	changes = 0;
	send(program, len, 160, len);
	expect(stored_is(program, len), "resending from the gap completes the upload");
	expect(changes == 1, "the player is told once");
	snprintf(wanted, sizeof(wanted), "P12%04X%08X", 368, (unsigned)crc);
	expect_report(wanted, "stored and waiting to run");
	stage = PROGRAM_RUNNING + 2;
	snprintf(wanted, sizeof(wanted), "P15%04X%08X", 368, (unsigned)crc);
	expect_report(wanted, "the player's verdict is passed on");
	expect(!program_proven(), "a new program is not proven");
	program_set_proven();
	expect(program_proven() && stored_is(program, len), "proving it keeps it");

	// Packets a sender should not send
	writes = erases = 0;
	chunk(program, len, 0);
	expect(!writes && !erases, "a chunk without an upload is ignored");
	expect(control(BEGIN, 0, 0) == ATT_ERR_INVALID_VALUE, "an empty upload is refused");
	expect(control(BEGIN, PROGRAM_MAX_BYTES + 1, 0) == ATT_ERR_INVALID_VALUE,
	       "an oversized upload is refused");
	expect(control(BEGIN, 0xffffffff, 0) == ATT_ERR_INVALID_VALUE, "also a huge one");
	expect(control(0xD2, len, crc) == ATT_ERR_INVALID_VALUE, "an unknown packet is refused");
	expect(!writes && !erases && stored_is(program, len), "none of them touched the program");

	// Damaged on the way
	expect(control(BEGIN, len, crc ^ 1) == SUCCESS, "begin with another checksum");
	expect(!program_stored(NULL), "begin removes the old program");
	send(program, len, 0, len);
	expect(!program_stored(NULL), "a damaged upload stores nothing");
	snprintf(wanted, sizeof(wanted), "P17%04X%08X", 368, (unsigned)(crc ^ 1));
	expect_report(wanted, "and is reported as failed");

	// More chunks than announced
	len = 40;
	crc = crc32(program, len);
	control(BEGIN, len, crc);
	send(program, sizeof(program), 0, sizeof(program));
	expect(stored_is(program, len), "chunks beyond the announced size are ignored");
	expect(!program_proven(), "the new program is not proven");

	// The largest one, which must end exactly at the end of the store
	len = PROGRAM_MAX_BYTES;
	crc = crc32(program, len);
	control(BEGIN, len, crc);
	send(program, len, 0, len);
	expect(stored_is(program, len), "the largest program fits");

	// Flash that refuses a write
	control(BEGIN, len, crc);
	fail_writes = 1;
	send(program, len, 0, len);
	fail_writes = 0;
	expect(!program_stored(NULL), "a failed write stores nothing");
	expect(report()[2] == '7', "and is reported as failed");

	len = 362;
	crc = crc32(program, len);
	control(BEGIN, len, crc);
	send(program, len, 0, len);
	expect(stored_is(program, len), "the next upload works again");
	changes = 0;
	expect(control(ERASE, 0, 0) == SUCCESS && !program_stored(NULL), "erase removes it");
	expect(changes == 1, "and tells the player");
	expect(report()[2] == '0', "and reports none");

	// Whatever arrives, nothing may be written outside the store
	srand(1);
	for (int i = 0; i < 200000; i++) {
		uint8_t packet[17];

		for (int j = 0; j < 17; j++)
			packet[j] = rand();
		packet[0] |= 0xD0;
		if (rand() % 4 == 0)
			memset(packet + 3, 0, 2); // sizes that pass
		program_receive(packet);
		report();
		const uint8_t *p = program_stored(&len);
		if (p && (len > PROGRAM_MAX_BYTES || p + len > memory + sizeof(memory))) {
			expect(0, "random packets left an impossible program");
			break;
		}
	}
	expect(1, "random packets stay inside the store");

	puts(failed ? "FAILED" : "PASSED");
	return failed;
}
