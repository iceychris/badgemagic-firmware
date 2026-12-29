#include "update.h"

#include <string.h>

#include "CH58x_common.h"
#include "CH58xBLE_LIB.h"

/* The new image is collected in the upper half of the code flash and only
 * copied over the running firmware once its checksum matches. */
#define STAGING_ADDR (0x38000)
#define STAGING_SIZE (0x38000)
#define CHUNK_SIZE   (16)
#define SEQUENCE     (0x3F)

enum {
	BEGIN = 0xC0, // size
	CHECK,        // number of bytes the sender believes have arrived
	COMMIT,       // size, crc
	RUNNING,      // size, crc, offset: checks one slice of the firmware in place
};

// Checksums run in slices this long, a whole image at once would stall the link
#define SLICE_SIZE EEPROM_BLOCK_SIZE

static struct {
	uint32_t size, received, crc;
	int corrupt;
	uint8_t page[EEPROM_PAGE_SIZE];
} image;

static struct {
	uint32_t offset, crc;
} running;

// Keeps the compiler from treating flash address 0 as a null pointer
static const uint8_t *flash(volatile uint32_t addr)
{
	return (const uint8_t *)addr;
}

static uint32_t word(const uint8_t *bytes)
{
	uint32_t value;
	memcpy(&value, bytes, sizeof(value));
	return value;
}

#define CRC_INIT (~0u)

// Continues a CRC-32 whose final value is the complement of the result
static uint32_t crc32(uint32_t crc, const uint8_t *data, uint32_t len)
{
	while (len--) {
		crc ^= *data++;
		for (int bit = 0; bit < 8; bit++) {
			crc = (crc >> 1) ^ (0xEDB88320 & -(crc & 1));
		}
	}
	return crc;
}

static int fits(uint32_t size)
{
	return size && size <= STAGING_SIZE && size % EEPROM_PAGE_SIZE == 0;
}

static void store(const uint8_t *chunk)
{
	memcpy(image.page + image.received % EEPROM_PAGE_SIZE, chunk, CHUNK_SIZE);
	image.crc = crc32(image.crc, chunk, CHUNK_SIZE);
	image.received += CHUNK_SIZE;
	if (image.received % EEPROM_PAGE_SIZE) {
		return;
	}
	uint32_t addr = STAGING_ADDR + image.received - EEPROM_PAGE_SIZE;
	if (addr % EEPROM_BLOCK_SIZE == 0) {
		FLASH_ROM_ERASE(addr, EEPROM_BLOCK_SIZE);
	}
	FLASH_ROM_WRITE(addr, image.page, EEPROM_PAGE_SIZE);
	image.corrupt |= FLASH_ROM_VERIFY(addr, image.page, EEPROM_PAGE_SIZE);
}

static uint8_t check_running(uint32_t size, uint32_t crc, uint32_t offset)
{
	if (!fits(size) || offset >= size || (offset && offset != running.offset)) {
		return ATT_ERR_INVALID_VALUE;
	}
	uint32_t len = size - offset < SLICE_SIZE ? size - offset : SLICE_SIZE;
	running.crc = crc32(offset ? running.crc : CRC_INIT, flash(offset), len);
	running.offset = offset + len;
	return running.offset < size || ~running.crc == crc
		? SUCCESS : ATT_ERR_INVALID_VALUE;
}

/* Runs from RAM and calls nothing in flash, because it erases the firmware
 * it was called from. */
__HIGH_CODE
__attribute__((noinline, noreturn, optimize("no-tree-loop-distribute-patterns")))
static void replace_firmware(const uint32_t *staged, uint32_t size)
{
	uint32_t page[EEPROM_PAGE_SIZE / sizeof(uint32_t)];

	for (uint32_t addr = 0; addr < size; addr += EEPROM_PAGE_SIZE) {
		if (addr % EEPROM_BLOCK_SIZE == 0) {
			FLASH_ROM_ERASE(addr, EEPROM_BLOCK_SIZE);
		}
		for (uint32_t i = 0; i < EEPROM_PAGE_SIZE / sizeof(uint32_t); i++) {
			page[i] = *staged++;
		}
		FLASH_ROM_WRITE(addr, page, EEPROM_PAGE_SIZE);
	}
	SYS_ResetExecute();
	while (1);
}

__attribute__((noinline))
uint8_t update_receive(const uint8_t *packet)
{
	uint8_t op = packet[0];
	uint32_t size = word(packet + 1);
	uint32_t crc = word(packet + 5);

	if (op < BEGIN) {
		// Lost or repeated chunks are skipped; CHECK tells the sender to resend
		int in_order = (op & SEQUENCE) == (image.received / CHUNK_SIZE & SEQUENCE);
		if (in_order && image.received < image.size) {
			store(packet + 1);
		}
		return SUCCESS;
	}

	switch (op) {
	case BEGIN:
		if (!fits(size)) {
			return ATT_ERR_INVALID_VALUE;
		}
		image.size = size;
		image.received = 0;
		image.crc = CRC_INIT;
		image.corrupt = 0;
		return SUCCESS;

	case CHECK:
		return image.received == size ? SUCCESS : ATT_ERR_INVALID_VALUE;

	case RUNNING:
		return check_running(size, crc, word(packet + 9));

	case COMMIT: {
		int complete = image.size && size == image.size && image.received == size;
		if (!complete || image.corrupt || ~image.crc != crc) {
			return ATT_ERR_INVALID_VALUE;
		}
		uint32_t irq;
		SYS_DisableAllIrq(&irq);
		replace_firmware((const uint32_t *)flash(STAGING_ADDR), size);
	}
	}
	return ATT_ERR_INVALID_VALUE;
}
