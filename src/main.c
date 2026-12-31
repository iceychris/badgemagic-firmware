#include "CH58x_common.h"
#include "CH58x_sys.h"
#include "CH58xBLE_LIB.h"

#include "leddrv.h"
#include "button.h"
#include "bmlist.h"
#include "resource.h"
#include "animation.h"
#include "font.h"

#include "power.h"
#include "heap.h"
#include "player.h"
#include "data.h"

#include "ble/setup.h"
#include "ble/profile.h"

#include "usb/usb.h"

#define BRIGHTNESS_LEVELS   (4)

// Column pairs per second. Each one takes BRIGHTNESS_LEVELS timer periods and
// is lit for brightness + 1 of them.
#define SCAN_F          (2000)
#define SCAN_T          (FREQ_SYS / SCAN_F / BRIGHTNESS_LEVELS)

#define NEXT_STATE(v, min, max) \
				(v)++; \
				if ((v) >= (max)) \
					(v) = (min)

enum MODES {
	BOOT = 0,
	NORMAL,
	POWER_OFF,
	MODES_COUNT,
};

#define ANI_BASE_SPEED_T      (200000) // uS
#define ANI_MARQUE_SPEED_T    (100000) // uS
#define ANI_FLASH_SPEED_T     (500000) // uS
#define SCAN_BOOTLD_BTN_SPEED_T         (200000) // uS
// Polls of the held KEY2, well beyond the time it takes to open pairing with
// the same button: about 3 s until BOOT shows, 5 s until the bootloader starts
#define BOOTLD_NOTICE_POLLS             (15)
#define BOOTLD_RESET_POLLS              (25)
#define ANI_SPEED_STRATEGY(speed_level) \
				(ANI_BASE_SPEED_T - ((speed_level) \
				* ANI_BASE_SPEED_T / 8))

#define ANI_NEXT_STEP       (1 << 0)
#define ANI_MARQUE          (1 << 1)
#define ANI_FLASH           (1 << 2)
#define SCAN_BOOTLD_BTN     (1 << 3)
#define BLE_NEXT_STEP       (1 << 4)
#define CHARGING_STEP       (1 << 5)

#define CHARGING_STEP_T     (500000) // uS

#define CHARGE_STT_PIN      GPIO_Pin_0 // PA0

static tmosTaskID common_taskid = INVALID_TASK_ID ;

volatile uint16_t fb[LED_COLS] = {0};

volatile int mode, is_play_sequentially = 1, brightness = 1;

static void change_brightness()
{
	NEXT_STATE(brightness, 0, BRIGHTNESS_LEVELS);
}

void leave_charging_screen()
{
	if (mode != BOOT)
		return;
	mode = NORMAL;
	memset((void *)fb, 0, sizeof(fb));
}

int charging_screen_shown()
{
	return mode == BOOT;
}

static void change_mode()
{
	if (mode == BOOT) {
		leave_charging_screen();
	} else {
		NEXT_STATE(mode, 0, MODES_COUNT);
	}
}

static void charging_step();

static void bm_transition()
{
	if (is_play_sequentially) {
		is_play_sequentially = 0;
		bmlist_gohead();
		return;
	}

	bmlist_gonext();
	if (bmlist_current() == bmlist_head()) {
		is_play_sequentially = 1;
		return;
	}
}
void play_splash(const xbm_t *xbm, int col, int row)
{
	while (ani_xbm_scrollup_pad(xbm, 11, 11, 11, fb, 0, 0) != 0) {
		DelayMs(30);
	}
}

void load_bmlist()
{
	if (data_get_header(0) == 0) // There is no bitmap stored in flash
		return; // skip

	bm_t *curr_bm = bmlist_current();

	for (int i=0; i<8; i++) {
		bm_t *bm = flash2newbm(i);
		if (bm == NULL)
			continue;
		bmlist_append(bm);
	}
	bmlist_gonext();

	bmlist_drop(curr_bm);
}

void poweroff()
{
	// Stop wasting energy
	GPIOA_ModeCfg(GPIO_Pin_All, GPIO_ModeIN_Floating);
	GPIOB_ModeCfg(GPIO_Pin_All, GPIO_ModeIN_Floating);

	// Configure wake-up
	GPIOA_ModeCfg(KEY1_PIN, KEY1_PULL_MODE);
	GPIOA_ITModeCfg(KEY1_PIN, KEY1_WAKE_EDGE);
	GPIOA_ModeCfg(CHARGE_STT_PIN, GPIO_ModeIN_PU);
	GPIOA_ITModeCfg(CHARGE_STT_PIN, GPIO_ITMode_FallEdge);
	PFIC_EnableIRQ(GPIO_A_IRQn);
	PWR_PeriphWakeUpCfg(ENABLE, RB_SLP_GPIO_WAKE, Long_Delay);

	/* Good bye */
	LowPower_Shutdown(0);
}

// The boot ROM only looks at KEY2 after a power-on reset, which a plain software
// reset is not. Detuning the 32 kHz oscillator first makes it one: the vendor
// library does the same in HardFault_Handler and UserOptionByte_Active.
__HIGH_CODE
__attribute__((noinline, noreturn))
static void power_on_reset()
{
	uint32_t irqs;

	// An interrupt would outlast the few cycles a safe access stays open
	SYS_DisableAllIrq(&irqs);
	FLASH_ROM_SW_RESET();
	while (1) {
		sys_safe_access_enable();
		R16_INT32K_TUNE = 0xFFFF;
		sys_safe_access_enable();
		R8_RST_WDOG_CTRL |= RB_SOFTWARE_RESET;
		sys_safe_access_disable();
	}
}

static void scan_bootloader_button()
{
	static int hold;

	if (!isPressed(KEY2)) {
		if (hold >= BOOTLD_NOTICE_POLLS)
			ble_bootloader_notice(FALSE);
		hold = 0;
		return;
	}
	hold++;
	// Drawn on every poll, as a streamed frame may replace it
	if (hold >= BOOTLD_NOTICE_POLLS)
		ble_bootloader_notice(TRUE);
	if (hold > BOOTLD_RESET_POLLS)
		power_on_reset();
}

static uint16_t common_tasks(tmosTaskID task_id, uint16_t events)
{
	static int marque_step, flash_step;

	if(events & SYS_EVENT_MSG) {
		uint8 *pMsg = tmos_msg_receive(common_taskid);
		if(pMsg != NULL)
		{
			tmos_msg_deallocate(pMsg);
		}
		return (events ^ SYS_EVENT_MSG);
	}

	if(events & ANI_NEXT_STEP) {

		static int (*animations[])(bm_t *bm, uint16_t *fb) = {
			ani_scroll_left,
			ani_scroll_right,
			ani_scroll_up,
			ani_scroll_down,
			ani_fixed,
			ani_animation,
			ani_snowflake,
			ani_picture,
			ani_laser
		};

		bm_t *bm = bmlist_current();
		if (animations[LEGACY_GET_ANIMATION(bm->modes)])
			if (animations[LEGACY_GET_ANIMATION(bm->modes)](bm, fb) == 0
				&& is_play_sequentially) {
				bmlist_gonext();
			}

		if (bm->is_flash) {
			ani_flash(bm, fb, flash_step);
		}
		if (bm->is_marquee) {
			ani_marque(bm, fb, marque_step);
		}

		uint32_t t = ANI_SPEED_STRATEGY(LEGACY_GET_SPEED(bm->modes));
		tmos_start_task(common_taskid, ANI_NEXT_STEP, t / 625);

		return events ^ ANI_NEXT_STEP;
	}

	if (events & ANI_MARQUE) {
		bm_t *bm = bmlist_current();
		marque_step++;
		if (bm->is_marquee) {
			ani_marque(bm, fb, marque_step);
		}

		return events ^ ANI_MARQUE;
	}

	if (events & SCAN_BOOTLD_BTN) {
		scan_bootloader_button();

		return events ^ SCAN_BOOTLD_BTN;
	}

	if (events & ANI_FLASH) {
		bm_t *bm = bmlist_current();
		flash_step++;

		if (bm->is_flash) {
			ani_flash(bm, fb, flash_step);
		}
		/* After flash is applied, it will potentialy overwrite the marque
		effect after it just wrote, results in flickering. So here apply the
		marque effect again */
		if (bm->is_marquee) {
			ani_marque(bm, fb, marque_step);
		}

		return events ^ ANI_FLASH;
	}

	if (events & BLE_NEXT_STEP) {
		ani_xbm_next_frame(&bluetooth, fb, 10, 0);

		return events ^ BLE_NEXT_STEP;
	}

	if (events & CHARGING_STEP) {
		charging_step();

		return events ^ CHARGING_STEP;
	}

	return 0;
}

void ble_setup()
{
	ble_hardwareInit();
	tmos_clockInit();

	peripheral_init();
	ble_disable_advertise();

	devInfo_registerService();
	legacy_registerService();
}

static void usb_receive(uint8_t *buf, uint16_t len)
{
	static uint16_t rx_len, data_len;
	static uint8_t *data;

	PRINT("dump first 8 bytes: %02x %02x %02x %02x %02x %02x %02x %02x\n",
				buf[0], buf[1], buf[2], buf[3],
				buf[4], buf[5], buf[6], buf[7]);

	if (rx_len == 0) {
		if (memcmp(buf, "wang", 5))
			return;

		int init_len = len > LEGACY_HEADER_SIZE ? len : sizeof(data_legacy_t);
		init_len += MAX_PACKET_SIZE;
		data = malloc(init_len);
	}

	if (data == NULL)
		return;

	// The last packet may reach past the end of the data
	if (data_len && rx_len + len > data_len + MAX_PACKET_SIZE)
		len = data_len + MAX_PACKET_SIZE - rx_len;
	memcpy(data + rx_len, buf, len);
	rx_len += len;

	// The sizes are only there once the whole header has arrived
	if (!data_len && rx_len >= LEGACY_HEADER_SIZE) {
		data_legacy_t *d = (data_legacy_t *)data;
		uint32_t total = LEGACY_HEADER_SIZE
				+ LED_ROWS * bigendian16_sum(d->sizes, 8);
		uint8_t *grown = total <= UINT16_MAX - MAX_PACKET_SIZE
				? realloc(data, total + MAX_PACKET_SIZE) : NULL;
		if (grown == NULL) {
			// Too long for the RAM: drop it and wait for the next header
			free(data);
			data = NULL;
			rx_len = 0;
			return;
		}
		data = grown;
		data_len = total;
	}

	if ((rx_len > LEGACY_HEADER_SIZE) && rx_len >= data_len) {
		data_flatSave(data, data_len);
		SYS_ResetExecute();
	}
}

void spawn_tasks()
{
	common_taskid = TMOS_ProcessEventRegister(common_tasks);

	// tmos_start_reload_task(common_taskid, ANI_MARQUE, ANI_MARQUE_SPEED_T / 625);
	// tmos_start_reload_task(common_taskid, ANI_FLASH, ANI_FLASH_SPEED_T / 625);
	tmos_start_reload_task(common_taskid, SCAN_BOOTLD_BTN, 
	 			SCAN_BOOTLD_BTN_SPEED_T / 625);
	// tmos_start_task(common_taskid, ANI_NEXT_STEP, 500000 / 625);

	tmos_start_reload_task(common_taskid, CHARGING_STEP, CHARGING_STEP_T / 625);
	tmos_set_event(common_taskid, CHARGING_STEP);
}

void ble_start()
{
	ble_enable_advertise();

	tmos_stop_task(common_taskid, ANI_NEXT_STEP);
	tmos_stop_task(common_taskid, ANI_MARQUE);
	tmos_stop_task(common_taskid, ANI_FLASH);
	memset(fb, 0, sizeof(fb));

	// tmos_start_reload_task(common_taskid, BLE_NEXT_STEP, 500000 / 625);
}

void handle_mode_transition()
{
	static int prev_mode;
	if (prev_mode == mode) return;

	switch (mode)
	{
	case POWER_OFF:
		poweroff();
		break;
	
	default:
		break;
	}
	prev_mode = mode;
}

static void debug_init()
{
	GPIOA_SetBits(GPIO_Pin_9);
	GPIOA_ModeCfg(GPIO_Pin_8, GPIO_ModeIN_PU);
	GPIOA_ModeCfg(GPIO_Pin_9, GPIO_ModeOut_PP_5mA);
	UART1_DefInit();
	UART1_BaudRateCfg(921600);
}

static int read_batt_raw()
{
	int ret = 0;
	/* adc 1 - pa5 */
	GPIOA_ModeCfg(GPIO_Pin_5, GPIO_ModeIN_Floating);
	ADC_ExtSingleChSampInit(SampleFreq_3_2, ADC_PGA_0);

	int16_t RoughCalib_Value = ADC_DataCalib_Rough();

	ADC_ChannelCfg(1);

	for(int i = 0; i < 20; i++) {
		ret += ADC_ExcutSingleConver() + RoughCalib_Value;
	}

	return ret / 20;
}

static int is_charging()
{
	GPIOA_ModeCfg(CHARGE_STT_PIN, GPIO_ModeIN_PU);
	return GPIOA_ReadPortPin(CHARGE_STT_PIN) == 0;
}

static void disp_bat_stt(int bat_percent, int col, int row)
{
	if (bat_percent < 0) {
		xbm2fb(&batwarn_xbm, fb, col, row);
		return;
	}

	xbm2fb(&bat_xbm, fb, col, row);
	bat_percent /= 10;
	for (int i=1; i <= bat_percent; i++) {
		fb[col + i] = fb[col];
	}
}

// Integer millivolts: floating point would pull 5 KB of soft-float into flash
#define ZERO_PERCENT_THRES      (3300) // mV
#define _100_PERCENT_THRES      (4200) // mV
#define ADC_MAX_VAL             (4096) // 12 bit
#define ADC_MAX_VOLT            (2100) // mV
#define R1                      (182) // kOhm
#define R2                      (100) // kOhm
#define PERCENT_RANGE           (_100_PERCENT_THRES - ZERO_PERCENT_THRES)
#define ADC2VOLT(raw)           ((raw) * ADC_MAX_VOLT / ADC_MAX_VAL)
#define VOLT_DIV_INV(v)         ((v) * (R1 + R2) / R2) // Undoes the voltage divider

static int bat_raw2percent(int r)
{
	int strip = VOLT_DIV_INV(ADC2VOLT(r)) - ZERO_PERCENT_THRES;
	if (strip < PERCENT_RANGE) {
		// Negative values meaning the battery is not connected or died
		return strip * 100 / PERCENT_RANGE;
	}
	return 100;
}

// Runs as a task next to the Bluetooth stack, so that the badge can be
// reached and updated while it charges
static void charging_step()
{
	static int step;

	if (mode != BOOT) {
		tmos_stop_task(common_taskid, CHARGING_STEP);
		return;
	}

	int percent = bat_raw2percent(read_batt_raw());
	if (is_charging()) {
		disp_bat_stt((step % 2) ? percent : 0, 2, 2);
		if (ani_xbm_next_frame(&fabm_xbm, fb, 16, 0) == 0) {
			fb_puts(VERSION_ABBR, sizeof(VERSION_ABBR), 16, 2);
			fb_putchar(' ', 40, 2);
		}
	} else if (step == 0) {
		disp_bat_stt(percent, 7, 2);
	} else {
		leave_charging_screen();
	}
	step++;

	// KEY1 may have ended the screen from its interrupt while this drew
	if (mode != BOOT)
		memset((void *)fb, 0, sizeof(fb));
}

static void key2_pressed(void)
{
	if (!ble_cancel_pairing())
		player_next_program();
}

static void key1_held(void)
{
	if (!ble_forget_bonds())
		change_brightness();
}

int main()
{
	ram_paint();
	SetSysClock(CLK_SOURCE_PLL_60MHz);

	debug_init();
	PRINT("\nDebug console is on UART%d\n", DEBUG);

	cdc_onWrite(usb_receive);
	hiddev_onWrite(usb_receive);
	usb_start();

	led_init();
	TMR0_TimerInit(SCAN_T);
	TMR0_ITCfg(ENABLE, TMR0_3_IT_CYC_END);
	PFIC_EnableIRQ(TMR0_IRQn);

	bmlist_init(LED_COLS * 4);

	btn_init();
	btn_onOnePress(KEY1, change_mode);
	btn_onOnePress(KEY2, key2_pressed);
	btn_onLongPress(KEY1, key1_held);
	btn_onLongPress(KEY2, ble_pairing_button);

	//play_splash(&splash, 0, 0);

	//load_bmlist();

	// set all pixels to same value for debug (find crashes)
	// memset(fb, 0xbeef, sizeof(fb));

	// The radio must preempt these: a late radio interrupt breaks the
	// integrity check of an encrypted link, which drops the connection
	PFIC_SetPriority(TMR0_IRQn, 0x80);
	PFIC_SetPriority(TMR3_IRQn, 0x80);
	PFIC_SetPriority(USB_IRQn, 0x80);

	ble_setup();

	ble_enable_advertise();
	spawn_tasks();
	player_init();

	while (1) {
		handle_mode_transition();
		TMOS_SystemProcess();
	}
}

__INTERRUPT
__HIGH_CODE
void TMR0_IRQHandler(void)
{
	static int period;

	if (TMR0_GetITFlag(TMR0_3_IT_CYC_END)) {
		int dcol = period / BRIGHTNESS_LEVELS;
		int phase = period % BRIGHTNESS_LEVELS;

		if (phase == 0)
			led_write2dcol(dcol, fb[dcol * 2], fb[dcol * 2 + 1]);
		else if (phase == brightness + 1)
			leds_releaseall();

		period = (period + 1) % (LED_COLS / 2 * BRIGHTNESS_LEVELS);

		TMR0_ClearITFlag(TMR0_3_IT_CYC_END);
	}
}
