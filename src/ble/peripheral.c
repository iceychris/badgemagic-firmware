#include <string.h>

#include "CH58x_common.h"
#include "CH58xBLE_LIB.h"
#include "setup.h"
#include "../player.h"

#include "../font.h"
#include "../leddrv.h"
#include "../power.h"

#define ADV_UUID    (0xFEE0)

static uint8 taskid = INVALID_TASK_ID;

typedef struct
{
	uint16 connHandle; // Connection handle of current connection
	uint16 connInterval;
	uint16 connSlaveLatency;
	uint16 connTimeout;
} peripheralConnItem_t;

#define SBP_PARAM_UPDATE_DELAY 1600 // Parameter update delay (unit of 0.625ms)
#define SLAVE_LATENCY       0

#define MIN_ADV_INTERVAL    100 // Advertising interval (units of 0.625ms)
#define MAX_ADV_INTERVAL    200 // Advertising interval (units of 0.625ms)

#define MIN_CONN_INTERVAL   20 // Connection interval (units of 1.25ms)
#define MAX_CONN_INTERVAL   100 // Connection interval (units of 1.25ms)

#define CONN_TIMEOUT        100 // Supervision timeout (units of 10ms)

#define PAIRING_TIMEOUT     48000 // Time a link may stay unauthenticated (units of 0.625ms)
#define PAIRING_WINDOW      96000 // Time new devices may pair after the button (units of 0.625ms)
#define NOTICE_TIME         3200 // Time a notice stays on the display (units of 0.625ms)
#define RETRY_DELAY         160 // (units of 0.625ms)

#define PAIRING_TIMEOUT_EVT (1 << 0)
#define FORGET_BONDS_EVT    (1 << 1)
#define CLEAR_NOTICE_EVT    (1 << 2)
#define PAIRING_BUTTON_EVT  (1 << 3)
#define CLOSE_PAIRING_EVT   (1 << 4)
#define CANCEL_PAIRING_EVT  (1 << 5)

extern volatile uint16_t fb[LED_COLS];

// GAP - SCAN RSP data (max size = 31 bytes)
static const uint8 scanRspData[] = {
	// complete name
	16, // length of this section
	GAP_ADTYPE_LOCAL_NAME_COMPLETE,
	'L', 'E','D', ' ',
	'B', 'a','d', 'g', 'e', ' ',
	'M', 'a','g', 'i', 'c',

	// connection interval range
	0x05, // length of this section
	GAP_ADTYPE_SLAVE_CONN_INTERVAL_RANGE,
	LO_UINT16(MIN_CONN_INTERVAL),
	HI_UINT16(MIN_CONN_INTERVAL),
	LO_UINT16(MAX_CONN_INTERVAL),
	HI_UINT16(MAX_CONN_INTERVAL),

	// Tx power level
	0x02, // length of this data
	GAP_ADTYPE_POWER_LEVEL,
	9 // 9dBm
};

// GAP - Advertisement data (max size = 31 bytes)
// keep short, save energy, save the planet
static const uint8 advertData[] = {
	0x02, // section length
	GAP_ADTYPE_FLAGS,
	GAP_ADTYPE_FLAGS_GENERAL | GAP_ADTYPE_FLAGS_BREDR_NOT_SUPPORTED,

	// advertise UUID
	0x03, // section length
	GAP_ADTYPE_16BIT_MORE,
	LO_UINT16(ADV_UUID),
	HI_UINT16(ADV_UUID)
};

// GAP GATT Attributes
static const uint8 devName[GAP_DEVICE_NAME_LEN] = "LED Badge Magic";

// Connection item list
static peripheralConnItem_t conn_list;

static void initConn(peripheralConnItem_t *conn)
{
	conn->connHandle = GAP_CONNHANDLE_INIT;
	conn->connInterval = 0;
	conn->connSlaveLatency = 0;
	conn->connTimeout = 0;
}

static int is_connected()
{
	return conn_list.connHandle != GAP_CONNHANDLE_INIT;
}

// Set while the display shows a pairing notice instead of a frame
static uint8 notice_shown = FALSE;
static uint32_t notice_sum;

static uint32_t fb_sum()
{
	uint32_t sum = 0;
	for(int i = 0; i < LED_COLS; i++) {
		sum = sum * 31 + fb[i];
	}
	return sum;
}

static void show_notice(char *text)
{
	leave_charging_screen();
	memset((void *)fb, 0, sizeof(fb));
	fb_puts(text, 6, 4, 2);
	notice_sum = fb_sum();
	player_hold(TRUE);
	notice_shown = TRUE;
}

static void clear_notice()
{
	player_hold(FALSE);
	if(notice_shown) {
		// A streamed frame may have replaced the notice already
		if(fb_sum() == notice_sum) {
			memset((void *)fb, 0, sizeof(fb));
		}
		notice_shown = FALSE;
	}
}

// The passcode is readable by anyone near the badge, so new devices only
// pair for a while after its owner pressed the button. The display shows PAIR
// for as long as this is set, or the passcode.
static volatile uint8 pairing_open = FALSE;
// Set once the current link was given a passcode
static uint8 passcode_given = FALSE;

static int is_authenticated()
{
	return is_connected() && linkDB_State(conn_list.connHandle, LINK_AUTHENTICATED);
}

static void close_pairing()
{
	pairing_open = FALSE;
	tmos_stop_task(taskid, CLOSE_PAIRING_EVT);
}

static void show_pairing_state()
{
	if(pairing_open) {
		show_notice("PAIR");
	} else {
		clear_notice();
	}
}

static void pairing_onPasscode(uint8_t *deviceAddr, uint16_t connHandle,
				uint8_t uiInputs, uint8_t uiOutputs)
{
	if(!pairing_open) {
		GAPRole_TerminateLink(connHandle);
		return;
	}

	// The stack's generator alone is predictable; the free-running timers
	// are read at a moment set by the radio, which an attacker cannot time
	uint32_t passcode = (tmos_rand() ^ (R32_TMR3_COUNT * 2654435761u)
				^ R32_TMR0_COUNT) % 1000000;

	char digits[] = "000000";
	uint32_t rest = passcode;
	for(int i = 5; i >= 0; i--, rest /= 10) {
		digits[i] = '0' + rest % 10;
	}
	show_notice(digits);
	passcode_given = TRUE;

	GAPBondMgr_PasscodeRsp(connHandle, SUCCESS, passcode);
}

static void pairing_onState(uint16_t connHandle, uint8_t state, uint8_t status)
{
	if(state == GAPBOND_PAIRING_STATE_STARTED) {
		return;
	}
	if(status != SUCCESS) {
		GAPRole_TerminateLink(connHandle);
		return;
	}
	if(state == GAPBOND_PAIRING_STATE_COMPLETE) {
		close_pairing();
		show_notice("PAIRED");
		tmos_start_task(taskid, CLEAR_NOTICE_EVT, NOTICE_TIME);
		return;
	}
	if(pairing_open && !passcode_given) {
		// A device that is paired already would keep new ones out
		GAPRole_TerminateLink(connHandle);
		return;
	}
	// Otherwise PAIRED is on the display and goes away by itself
	if(!notice_shown) {
		clear_notice();
	}
}

static void processTMOSMsg(tmos_event_hdr_t *pMsg)
{
	switch(pMsg->event) {
		default:
			break;
	}
}

static void enable_advertising(uint8_t enable)
{
	GAPRole_SetParameter(GAPROLE_ADVERT_ENABLED, sizeof(uint8), &enable);
}

static void link_onEstablished(gapRoleEvent_t *pe)
{
	gapEstLinkReqEvent_t *e = (gapEstLinkReqEvent_t *)pe;

	if(is_connected()) {
		// Only allow 1 connection, so the new connection will be dropped:
		GAPRole_TerminateLink(e->connectionHandle);
		GAPRole_PeripheralConnParamUpdateReq(e->connectionHandle,
					MIN_CONN_INTERVAL,
					MAX_CONN_INTERVAL,
					SLAVE_LATENCY,
					CONN_TIMEOUT,
					taskid);
		return;
	}
	passcode_given = FALSE;
	conn_list.connHandle = e->connectionHandle;
	conn_list.connInterval = e->connInterval;
	conn_list.connSlaveLatency = e->connLatency;
	conn_list.connTimeout = e->connTimeout;
	enable_advertising(FALSE);
	leave_charging_screen();
	// Securing the link must not compete with an animation for the CPU
	player_hold(TRUE);
	// An unpaired central must not hold the only connection forever
	tmos_start_task(taskid, PAIRING_TIMEOUT_EVT, PAIRING_TIMEOUT);
}

static void link_onTerminated(gapRoleEvent_t *pe)
{
	gapTerminateLinkEvent_t *event = (gapTerminateLinkEvent_t *)pe;
	GAPRole_TerminateLink(pe->linkCmpl.connectionHandle);
	enable_advertising(TRUE);

	if(event->connectionHandle == conn_list.connHandle) {
		tmos_stop_task(taskid, PAIRING_TIMEOUT_EVT);
		show_pairing_state();
		conn_list.connHandle = GAP_CONNHANDLE_INIT;
		conn_list.connInterval = 0;
		conn_list.connSlaveLatency = 0;
		conn_list.connTimeout = 0;
	} else {
		// Requested connection is not existed in connection list
	}
}

static void gap_onParamUpdate(uint16 connHandle, uint16 connInterval,
				uint16 connSlaveLatency, uint16 connTimeout)
{
	conn_list.connHandle = connHandle;
	conn_list.connInterval = connInterval;
	conn_list.connSlaveLatency = connSlaveLatency;
	conn_list.connTimeout = connTimeout;
}

static void gap_onStateChange(gapRole_States_t newState, gapRoleEvent_t *pEvent)
{
	switch(newState & GAPROLE_STATE_ADV_MASK) {
	case GAPROLE_ADVERTISING:
		if(pEvent->gap.opcode == GAP_LINK_TERMINATED_EVENT) {
			link_onTerminated(pEvent);
		}
		break;

	case GAPROLE_CONNECTED:
		if(pEvent->gap.opcode == GAP_LINK_ESTABLISHED_EVENT) {
			link_onEstablished(pEvent);
		}
		break;

	case GAPROLE_WAITING:
		if(pEvent->gap.opcode == GAP_LINK_TERMINATED_EVENT) {
			link_onTerminated(pEvent);
		} else {
			// refer to pEvent->gap.opcode
		}
		break;

	default:
		break;
	}
}

// GAP Role Callbacks
static const gapRolesCBs_t gap_handlers = {
	gap_onStateChange,
	NULL,
	gap_onParamUpdate
};

// Broadcast Callbacks
static const gapRolesBroadcasterCBs_t broadcast_handlers = {
	NULL,
	NULL
};

// GAP Bond Manager Callbacks
static const gapBondCBs_t bond_managers = {
	pairing_onPasscode,
	pairing_onState,
	NULL
};


static uint16 peripheral_task(uint8 task_id, uint16 events)
{
	if(events & SYS_EVENT_MSG) { // Handle BLE stack message
		uint8 *pMsg = tmos_msg_receive(taskid);
		if(pMsg) {
			processTMOSMsg((tmos_event_hdr_t *)pMsg);
			tmos_msg_deallocate(pMsg);
		}
		return (events ^ SYS_EVENT_MSG);
	}

	if(events & PAIRING_TIMEOUT_EVT) {
		if(is_connected() && !linkDB_State(conn_list.connHandle, LINK_AUTHENTICATED)) {
			GAPRole_TerminateLink(conn_list.connHandle);
		}
		return (events ^ PAIRING_TIMEOUT_EVT);
	}

	if(events & FORGET_BONDS_EVT) {
		close_pairing();
		if(is_connected()) {
			// The stack only erases bonds while no link uses them
			GAPRole_TerminateLink(conn_list.connHandle);
			tmos_start_task(taskid, FORGET_BONDS_EVT, RETRY_DELAY);
		} else {
			GAPBondMgr_SetParameter(GAPBOND_ERASE_ALLBONDS, 0, NULL);
			show_notice("UNPAIR");
			tmos_start_task(taskid, CLEAR_NOTICE_EVT, NOTICE_TIME);
		}
		return (events ^ FORGET_BONDS_EVT);
	}

	if(events & PAIRING_BUTTON_EVT) {
		if(pairing_open) {
			tmos_set_event(taskid, CANCEL_PAIRING_EVT);
		} else {
			pairing_open = TRUE;
			tmos_stop_task(taskid, CLEAR_NOTICE_EVT);
			show_notice("PAIR");
			if(is_connected()) {
				// The badge has room for one link and is only visible without one
				GAPRole_TerminateLink(conn_list.connHandle);
			}
			tmos_start_task(taskid, CLOSE_PAIRING_EVT, PAIRING_WINDOW);
		}
		return (events ^ PAIRING_BUTTON_EVT);
	}

	if(events & CANCEL_PAIRING_EVT) {
		close_pairing();
		if(is_connected() && !is_authenticated()) {
			GAPRole_TerminateLink(conn_list.connHandle);
		}
		clear_notice();
		return (events ^ CANCEL_PAIRING_EVT);
	}

	if(events & CLOSE_PAIRING_EVT) {
		pairing_open = FALSE;
		// A passcode stays until it was entered or its link ends
		if(!is_connected() || is_authenticated()) {
			clear_notice();
		}
		return (events ^ CLOSE_PAIRING_EVT);
	}

	if(events & CLEAR_NOTICE_EVT) {
		clear_notice();
		return (events ^ CLEAR_NOTICE_EVT);
	}

	return 0;
}

void ble_pairing_button(void)
{
	tmos_set_event(taskid, PAIRING_BUTTON_EVT);
}

int ble_cancel_pairing(void)
{
	if(!pairing_open) {
		return FALSE;
	}
	tmos_set_event(taskid, CANCEL_PAIRING_EVT);
	return TRUE;
}

int ble_forget_bonds(void)
{
	if(!pairing_open) {
		return FALSE;
	}
	tmos_set_event(taskid, FORGET_BONDS_EVT);
	return TRUE;
}

void ble_bootloader_notice(int on)
{
	if(on) {
		show_notice("BOOT");
	} else {
		show_pairing_state();
	}
}

void ble_enable_advertise()
{
	uint8 e = TRUE;
	GAPRole_SetParameter(GAPROLE_ADVERT_ENABLED, sizeof(uint8), &e);
}

void ble_disable_advertise()
{
	uint8 e = FALSE;
	GAPRole_SetParameter(GAPROLE_ADVERT_ENABLED, sizeof(uint8), &e);
}

static void gap_init()
{
	GAPRole_PeripheralInit();

	uint16 desired_min_interval = 6;
	uint16 desired_max_interval = 500;

	// Set the GAP Role Parameters (copied synchronously by LIBCH58xBLE)
	GAPRole_SetParameter(GAPROLE_SCAN_RSP_DATA, sizeof(scanRspData), (void *)scanRspData);
	GAPRole_SetParameter(GAPROLE_ADVERT_DATA, sizeof(advertData), (void *)advertData);
	GAPRole_SetParameter(GAPROLE_MIN_CONN_INTERVAL, sizeof(uint16), &desired_min_interval);
	GAPRole_SetParameter(GAPROLE_MAX_CONN_INTERVAL, sizeof(uint16), &desired_max_interval);
	
	// Set the GAP Characteristics
	GGS_SetParameter(GGS_DEVICE_NAME_ATT, GAP_DEVICE_NAME_LEN, (void *)devName);
	GAP_SetParamValue(TGAP_DISC_ADV_INT_MIN, MIN_ADV_INTERVAL);
	GAP_SetParamValue(TGAP_DISC_ADV_INT_MAX, MAX_ADV_INTERVAL);

	// Asking for security on connect makes the central pair before it sends
	// frames, which as write commands would otherwise be dropped silently
	uint8 pairMode = GAPBOND_PAIRING_MODE_INITIATE;
	uint8 mitm = TRUE;
	uint8 bonding = TRUE;
	uint8 ioCap = GAPBOND_IO_CAP_DISPLAY_ONLY;
	GAPBondMgr_SetParameter(GAPBOND_PERI_PAIRING_MODE, sizeof(uint8), &pairMode);
	GAPBondMgr_SetParameter(GAPBOND_PERI_MITM_PROTECTION, sizeof(uint8), &mitm);
	GAPBondMgr_SetParameter(GAPBOND_PERI_IO_CAPABILITIES, sizeof(uint8), &ioCap);
	GAPBondMgr_SetParameter(GAPBOND_PERI_BONDING_ENABLED, sizeof(uint8), &bonding);

	GAPRole_BroadcasterSetCB((gapRolesBroadcasterCBs_t *)&broadcast_handlers);

	GGS_AddService(GATT_ALL_SERVICES);
	GATTServApp_AddService(GATT_ALL_SERVICES);
}

void peripheral_init()
{
	taskid = TMOS_ProcessEventRegister(peripheral_task);

	initConn(&conn_list);
	gap_init();

	GAPRole_PeripheralStartDevice(taskid, (gapBondCBs_t *)&bond_managers,
				(gapRolesCBs_t *)&gap_handlers);
}
