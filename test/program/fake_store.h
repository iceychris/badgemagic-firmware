#ifndef __FAKE_STORE_H__
#define __FAKE_STORE_H__

#include <stdint.h>

// Stands in for the data flash and the Bluetooth headers of the firmware
#define SUCCESS               0x00
#define ATT_ERR_UNLIKELY      0x0e
#define ATT_ERR_INVALID_VALUE 0x80

#define STORE_PAGES 9
extern uint8_t fake_store[];
#define STORE ((const uint8_t *)fake_store)

// Like the flash: erasing sets a page to 0xFF and writing can only clear bits
int store_erase(uint32_t page);
int store_write(uint32_t offset, const void *data, uint32_t len);

#endif /* __FAKE_STORE_H__ */
