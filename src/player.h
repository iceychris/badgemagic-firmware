#ifndef __PLAYER_H__
#define __PLAYER_H__

// Runs a WebAssembly animation on the display, with or without a connection
void player_init(void);

// Switches to the next built-in program. Safe to call from an interrupt.
void player_next_program(void);

// Something arrived over Bluetooth: stay off the display and the CPU for a
// while, so streamed frames stay visible and an update keeps its link
void player_yield_to_stream(void);

// Stops the player while a link is being secured or a notice is on the
// display. Releasing it also yields, as the first write follows shortly.
void player_hold(int on);

#endif /* __PLAYER_H__ */
