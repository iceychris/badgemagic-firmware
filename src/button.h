#ifndef __BUTTON_H__
#define __BUTTON_H__

#include "CH58x_common.h"

enum keys {
	KEY1 = 0,
	KEY2,
	KEY_INDEX,
};

#define KEY2_PIN (GPIO_Pin_22) // PB
#define KEY1_PIN (GPIO_Pin_1) // PA

// KEY1 connects PA1 to VCC on most boards and to GND on some
#ifdef KEY1_ACTIVE_LOW
#define KEY1_PULL_MODE (GPIO_ModeIN_PU)
#define KEY1_WAKE_EDGE (GPIO_ITMode_FallEdge)
#define KEY1_IS_DOWN() (!GPIOA_ReadPortPin(KEY1_PIN))
#else
#define KEY1_PULL_MODE (GPIO_ModeIN_PD)
#define KEY1_WAKE_EDGE (GPIO_ITMode_RiseEdge)
#define KEY1_IS_DOWN() (GPIOA_ReadPortPin(KEY1_PIN))
#endif

#define isPressed(key) 		((key) ? \
				!GPIOB_ReadPortPin(KEY2_PIN) : \
				KEY1_IS_DOWN())

void btn_onOnePress(int key, void (*handler)(void));
void btn_onLongPress(int key, void (*handler)(void));
void btn_init();

#endif /* __BUTTON_H__ */
