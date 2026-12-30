#include <memory.h>
#include <stdlib.h>

#include "setup.h"
#include "CH58xBLE_LIB.h"
#include "CH58x_common.h"

#ifndef BLE_BUFF_LEN
#define BLE_BUFF_LEN 27
#endif
#ifndef BLE_BUFF_NUM
#define BLE_BUFF_NUM                        5
#endif
#ifndef BLE_TX_NUM_EVENT
#define BLE_TX_NUM_EVENT                    1
#endif
#ifndef BLE_TX_POWER
#define BLE_TX_POWER                        LL_TX_POWEER_6_DBM
#endif
#ifndef BLE_MEMHEAP_SIZE
// Peripheral-only (1 connection): disassembly puts init + active link + peak
// pairing/SNV transient around 3.8 KB; 4.5 KB leaves ~750 B of headroom.
#define BLE_MEMHEAP_SIZE                    (1024*4 + 512)
#endif
#ifndef CENTRAL_MAX_CONNECTION
#define CENTRAL_MAX_CONNECTION              0
#endif
#ifndef PERIPHERAL_MAX_CONNECTION
#define PERIPHERAL_MAX_CONNECTION           1
#endif

static __attribute__((aligned(4))) uint32_t MEM_BUF[BLE_MEMHEAP_SIZE / 4];

// Bonds live at the end of the data flash, clear of the bitmaps stored from its start
#define BOND_STORE_ADDR     (EEPROM_MAX_SIZE - 2 * EEPROM_PAGE_SIZE)

static uint32_t flash_read(uint32_t addr, uint32_t words, uint32_t *buf)
{
	EEPROM_READ(addr, buf, words * 4);
	return 0;
}

static uint32_t flash_write(uint32_t addr, uint32_t words, uint32_t *buf)
{
	EEPROM_ERASE(addr, words * 4);
	EEPROM_WRITE(addr, buf, words * 4);
	return 0;
}

static void lsi_calib(void)
{
	Calibration_LSI(Level_128);
}

void tmos_clockInit(void)
{
	sys_safe_access_enable();
	R8_CK32K_CONFIG &= ~(RB_CLK_OSC32K_XT | RB_CLK_XT32K_PON);
	sys_safe_access_enable();
	R8_CK32K_CONFIG |= RB_CLK_INT32K_PON;
	sys_safe_access_disable();
	lsi_calib();

	RTC_InitTime(2020, 1, 1, 0, 0, 0);
	TMOS_TimerInit(0);
}

void ble_hardwareInit(void)
{
	bleConfig_t cfg;
	memset(&cfg, 0, sizeof(bleConfig_t));

	cfg.MEMAddr = (uint32_t)MEM_BUF;
	cfg.MEMLen = (uint32_t)BLE_MEMHEAP_SIZE;
	cfg.BufMaxLen = (uint32_t)BLE_BUFF_LEN;
	cfg.BufNumber = (uint32_t)BLE_BUFF_NUM;
	cfg.TxNumEvent = (uint32_t)BLE_TX_NUM_EVENT;
	cfg.TxPower = (uint32_t)BLE_TX_POWER;
	cfg.ConnectNumber = (PERIPHERAL_MAX_CONNECTION & 3) | (CENTRAL_MAX_CONNECTION << 2);

	cfg.SelRTCClock = 1 << 7;

	cfg.SNVAddr = BOND_STORE_ADDR;
	cfg.SNVBlock = EEPROM_PAGE_SIZE;
	cfg.SNVNum = 1;
	cfg.readFlashCB = flash_read;
	cfg.writeFlashCB = flash_write;

	cfg.rcCB = lsi_calib;

	uint8_t m[6];
	GetMACAddress(m);
	memcpy(cfg.MacAddr, m, 6);

	BLE_LibInit(&cfg);
}
