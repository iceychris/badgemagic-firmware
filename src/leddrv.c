#include "leddrv.h"

#define LED_PINCOUNT (23)

// From this many lit LEDs on, a column pair gets the 20 mA pin drivers, so
// that its brightness does not drop with the number of lit LEDs.
#define STRONG_DRIVE_LEDS (6)

// Pin masks on port A and port B
typedef struct {
	uint32_t a;
	uint32_t b;
} pins_t;

#define PIN_A(n) { GPIO_Pin_##n, 0 }
#define PIN_B(n) { 0, GPIO_Pin_##n }

static const pins_t led_pins[LED_PINCOUNT] = {
	PIN_A(15), // A
	PIN_B(18), // B
	PIN_B(0),  // C
	PIN_B(7),  // D
	PIN_A(12), // E
	PIN_A(10), // F
	PIN_A(11), // G
	PIN_B(9),  // H
	PIN_B(8),  // I
#ifdef HARDWARE_REV3
	PIN_B(17), // J
	PIN_B(16), // K
#else
	PIN_B(15), // J
	PIN_B(14), // K
#endif
	PIN_B(13), // L
	PIN_B(12), // M
	PIN_B(5),  // N
	PIN_A(4),  // O
	PIN_B(3),  // P
	PIN_B(4),  // Q
	PIN_B(2),  // R
	PIN_B(1),  // S
#if defined(HARDWARE_REV3) || defined(LED_T_PB6)
	PIN_B(6),  // T
#else
	PIN_B(23), // T
#endif
	PIN_B(21), // U
	PIN_B(20), // V
	PIN_B(19), // W
};

static pins_t all_pins;

#define GPIO_REG(base, reg) (*(volatile uint32_t *)((base) + (reg)))

// All LED pins float while the levels change, so no LED of the wrong column
// lights up between the port writes.
__HIGH_CODE
static void drive(pins_t high, pins_t low, int strong)
{
	pins_t driven = { high.a | low.a, high.b | low.b };

	GPIO_REG(BA_PA, GPIO_DIR) &= ~all_pins.a;
	GPIO_REG(BA_PB, GPIO_DIR) &= ~all_pins.b;

	GPIO_REG(BA_PA, GPIO_OUT) = (GPIO_REG(BA_PA, GPIO_OUT) & ~all_pins.a) | high.a;
	GPIO_REG(BA_PB, GPIO_OUT) = (GPIO_REG(BA_PB, GPIO_OUT) & ~all_pins.b) | high.b;

	// Cleared for every floating pin: there the bit switches on a pull-down,
	// which lights LEDs faintly
	GPIO_REG(BA_PA, GPIO_PD_DRV) = (GPIO_REG(BA_PA, GPIO_PD_DRV) & ~all_pins.a)
				| (strong ? driven.a : 0);
	GPIO_REG(BA_PB, GPIO_PD_DRV) = (GPIO_REG(BA_PB, GPIO_PD_DRV) & ~all_pins.b)
				| (strong ? driven.b : 0);

	GPIO_REG(BA_PA, GPIO_DIR) |= driven.a;
	GPIO_REG(BA_PB, GPIO_DIR) |= driven.b;
}

void led_init()
{
	for (int i=0; i<LED_PINCOUNT; i++) {
		all_pins.a |= led_pins[i].a;
		all_pins.b |= led_pins[i].b;
	}
}

__HIGH_CODE
void leds_releaseall()
{
	drive((pins_t){ 0, 0 }, (pins_t){ 0, 0 }, 0);
}

// The pin of the column pair is high; every other pin with its bit set in
// val is low, which lights the LED between the two.
__HIGH_CODE
static void led_write2dcol_raw(int dcol, uint32_t val)
{
	pins_t low = { 0, 0 };
	int lit = 0;

	for (int i=0; i<LED_PINCOUNT; i++) {
		if (i == dcol) continue;
		if (val & 0x01) {
			low.a |= led_pins[i].a;
			low.b |= led_pins[i].b;
			lit++;
		}
		val >>= 1;
	}
	drive(led_pins[dcol], low, lit >= STRONG_DRIVE_LEDS);
}

__HIGH_CODE
static uint32_t combine_cols(uint16_t col1_val, uint16_t col2_val)
{
	uint32_t dval = 0;
	dval |= ((col1_val & 0x01) << (LED_ROWS*2));
	dval |= ((col2_val & 0x01) << (LED_ROWS*2+1));
	for (int i=0; i<LED_ROWS; i++) {
		col1_val >>= 1;
		col2_val >>= 1;

		dval >>= 2;
		dval |= ((col1_val & 0x01) << (LED_ROWS*2));
		dval |= ((col2_val & 0x01) << (LED_ROWS*2+1));
	}
	return dval;
}

__HIGH_CODE
void led_write2dcol(int dcol, uint16_t col1_val, uint16_t col2_val)
{
	// first leds in first two columns are switched
	if (dcol == 0) {
		uint16_t b1 = col1_val & 0x01;
		uint16_t b2 = col2_val & 0x01;
		col1_val = (col1_val & 0xFFFE) | b2;
		col2_val = (col2_val & 0xFFFE) | b1;
	}
	led_write2dcol_raw(dcol, combine_cols(col1_val, col2_val));
}
