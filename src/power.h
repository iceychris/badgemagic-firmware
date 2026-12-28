#ifndef __RESET_H__
#define __RESET_H__

static inline void reset_jump()
{
	asm volatile("j 0x00");
}

void poweroff();
// Hands the display over to whoever calls it
void leave_charging_screen();
int charging_screen_shown();

#endif /* __RESET_H__ */
