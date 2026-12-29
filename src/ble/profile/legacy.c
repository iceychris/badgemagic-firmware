#include "utils.h"

#include "../../data.h"
#include "../../power.h"
#include "../../update.h"
#include "../../program.h"
#include "../../leddrv.h"
#include "../../player.h"

static const uint16_t ServiceUUID = 0xFEE0;
static const gattAttrType_t service = {2, (uint8_t *)&ServiceUUID};

static const uint16_t RxCharUUID = 0xFEE1;
static const uint8 RxCharProps = GATT_PROP_WRITE | GATT_PROP_WRITE_NO_RSP;
static uint8 RxCharVal[16];

extern volatile uint16_t fb[LED_COLS];

static gattAttribute_t attr_table[] = {
	ATTR_DECLAR(primaryServiceUUID, 2, GATT_PERMIT_READ, &service),

	CHAR_DECLAR(&RxCharProps),
	CHAR_VAL_DECLAR(&RxCharUUID, 2, GATT_PERMIT_WRITE | GATT_PERMIT_AUTHEN_WRITE, RxCharVal),
};

/**
 * - 1 byte sequence number (valid values are 0-5)
 * - 16 bytes payload to write at offset into fb
 */
static bStatus_t receive(uint8_t *val, uint16_t len)
{
    if (len != 17) {
        return ATT_ERR_INSUFFICIENT_KEY_SIZE;
    }

    if (val[0] >= PROGRAM_PACKET) {
        return program_receive(val);
    }

    if (val[0] & UPDATE_PACKET) {
        player_yield_to_stream();
        return update_receive(val);
    }

    uint8_t sequence_number = val[0];
    if (sequence_number > 5) {
        return ATT_ERR_INSUFFICIENT_KEY_SIZE;
    }

    // Frames only reach the display complete, so a half-received one never shows
    static uint16_t incoming[LED_COLS];
    int is_last = sequence_number == 5;
    memcpy((uint8_t *)incoming + sequence_number * 16, val + 1, is_last ? 8 : 16);
    if (is_last) {
        memcpy((void *)fb, incoming, sizeof(incoming));
        player_yield_to_stream();
    }
    return SUCCESS;
}

static bStatus_t write_handler(uint16 connHandle, gattAttribute_t *pAttr,
				uint8 *pValue, uint16 len, uint16 offset, uint8 method)
{
	if(gattPermitAuthorWrite(pAttr->permissions)) {
		return ATT_ERR_INSUFFICIENT_AUTHOR;
	}

	// Write commands carry no response, so the stack has nothing to reject them with
	if(!linkDB_State(connHandle, LINK_AUTHENTICATED)) {
		return ATT_ERR_INSUFFICIENT_AUTHEN;
	}

	uint16_t uuid = BUILD_UINT16(pAttr->type.uuid[0], pAttr->type.uuid[1]);
	if(uuid == RxCharUUID) {
		return receive(pValue, len);
	}
	return ATT_ERR_ATTR_NOT_FOUND;
}

static const gattServiceCBs_t service_handlers = {
	NULL,
	write_handler,
	NULL
};

int legacy_registerService()
{
	uint8 status = SUCCESS;

	// LIBCH58xBLE only reads the callback struct; its header omits const
	status = GATTServApp_RegisterService(attr_table,
				GATT_NUM_ATTRS(attr_table),
				GATT_MAX_ENCRYPT_KEY_SIZE,
				(gattServiceCBs_t *)&service_handlers);
	return (status);
}