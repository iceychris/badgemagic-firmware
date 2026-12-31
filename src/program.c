#include <stddef.h>
#include <string.h>

#include "program.h"

#ifndef PROGRAM_HOST_TEST
#include "CH58x_common.h"
#include "CH58xBLE_LIB.h"

// Nine pages of the data flash. The bitmaps of the original firmware grow up
// from offset 0 and the Bluetooth bonds are in the page at 0x7E00.
#define STORE_ADDR (0x7000)
#define STORE      ((const uint8_t *)(DATA_FLASH_ADDR + STORE_ADDR))

static int store_erase(uint32_t page)
{
	return EEPROM_ERASE(STORE_ADDR + page, EEPROM_PAGE_SIZE) != 0;
}

static int store_write(uint32_t offset, const void *data, uint32_t len)
{
	return EEPROM_WRITE(STORE_ADDR + offset, (void *)data, len) != 0;
}

// The data flash is read through the flash routine like everywhere else in
// this firmware: what a plain memory read at its address returned did not
// match what had been written. out must be aligned to 4 bytes.
static void store_read(uint32_t offset, void *out, uint32_t len)
{
	EEPROM_READ(STORE_ADDR + offset, out, len);
}
#else
static void store_read(uint32_t offset, void *out, uint32_t len)
{
	memcpy(out, STORE + offset, len);
}
#endif

#define PAGE     (256)
#define CODE     PAGE // the program follows the page with the header
#define CHUNK    (16)
#define SEQUENCE (0x1F)
#define MAGIC    (0x31504D42) // "BMP1"

enum {
	BEGIN = PROGRAM_PACKET, // size, crc
	ERASE,
	DATA = 0xE0,            // or'ed with the sequence number, then a chunk
};

// Written once the program has arrived intact, so a torn upload leaves none.
// proven stays erased until program_set_proven() clears it.
typedef struct {
	uint32_t magic, len, crc, proven;
} header_t;

static struct {
	uint16_t size, received; // size is 0 unless an upload is under way
	uint32_t crc;
	uint8_t failed;
} upload;

// A copy of the store in RAM, which the player runs the program from
static struct {
	header_t header;
	uint32_t code[PROGRAM_MAX_BYTES / sizeof(uint32_t)];
	uint8_t valid;
} copy;

static const header_t *header(void)
{
	if (!copy.valid) {
		store_read(0, &copy.header, sizeof(copy.header));
		if (copy.header.magic == MAGIC && copy.header.len
		    && copy.header.len <= PROGRAM_MAX_BYTES)
			store_read(CODE, copy.code, (copy.header.len + 3) & ~3u);
		copy.valid = 1;
	}
	return &copy.header;
}

static uint32_t word(const uint8_t *bytes)
{
	uint32_t value;
	memcpy(&value, bytes, sizeof(value));
	return value;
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

const uint8_t *program_stored(uint32_t *len)
{
	const header_t *h = header();

	if (h->magic != MAGIC || !h->len || h->len > PROGRAM_MAX_BYTES)
		return NULL;
	if (len)
		*len = h->len;
	return (const uint8_t *)copy.code;
}

int program_proven(void)
{
	return !header()->proven;
}

void program_set_proven(void)
{
	uint32_t proven = 0;

	store_write(offsetof(header_t, proven), &proven, sizeof(proven));
	copy.valid = 0;
}

static void finish(void)
{
	header_t h = { MAGIC, upload.size, upload.crc };

	store_read(CODE, copy.code, (upload.size + 3) & ~3u);
	upload.failed |= crc32((const uint8_t *)copy.code, upload.size) != upload.crc;
	if (!upload.failed)
		upload.failed = store_write(0, &h, offsetof(header_t, proven));
	copy.valid = 0;
	upload.size = 0;
	player_program_changed();
}

uint8_t program_receive(const uint8_t *packet)
{
	uint8_t op = packet[0];
	uint32_t size = word(packet + 1);

	if (op >= DATA) {
		// Lost or repeated chunks are skipped; the report tells the sender
		// where to continue
		if ((op & SEQUENCE) != (upload.received / CHUNK & SEQUENCE)
		    || upload.received >= upload.size)
			return SUCCESS;
		uint32_t offset = CODE + upload.received;
		// The flash routine wants its buffer aligned to 4 bytes, which the
		// chunk inside the packet is not
		uint32_t chunk[CHUNK / sizeof(uint32_t)];
		memcpy(chunk, packet + 1, CHUNK);
		if (offset % PAGE == 0)
			upload.failed |= store_erase(offset);
		upload.failed |= store_write(offset, chunk, CHUNK);
		upload.received += CHUNK;
		if (upload.received >= upload.size)
			finish();
		return SUCCESS;
	}

	if (op == BEGIN && (!size || size > PROGRAM_MAX_BYTES))
		return ATT_ERR_INVALID_VALUE;
	if (op != BEGIN && op != ERASE)
		return ATT_ERR_INVALID_VALUE;

	// Without its header the old program is gone, whatever comes next
	memset(&upload, 0, sizeof(upload));
	upload.failed = store_erase(0);
	copy.valid = 0;
	player_program_changed();
	if (op == BEGIN) {
		upload.size = size;
		upload.crc = word(packet + 5);
	}
	return upload.failed ? ATT_ERR_UNLIKELY : SUCCESS;
}

static void hex(uint8_t *out, uint32_t value, int digits)
{
	while (digits--) {
		out[digits] = "0123456789ABCDEF"[value & 15];
		value >>= 4;
	}
}

void program_report(uint8_t *out)
{
	int stored = program_stored(NULL) != NULL;

	out[0] = 'P';
	out[1] = '1';
	out[2] = '0' + (upload.size ? PROGRAM_RECEIVING
			: upload.failed ? PROGRAM_FAILED
			: stored ? player_program_stage() : PROGRAM_NONE);
	hex(out + 3, upload.received, 4);
	hex(out + 7, stored ? header()->crc : upload.crc, 8);
}
