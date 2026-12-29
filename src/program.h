#ifndef __PROGRAM_H__
#define __PROGRAM_H__

#include <stdint.h>

// Receives a WebAssembly program over Bluetooth and keeps it in the data
// flash, where it survives a power cycle. README.md describes the protocol.

#define PROGRAM_PACKET     0xD0 // the first byte of a program packet is this or above
#define PROGRAM_MAX_BYTES  2048
#define PROGRAM_REPORT_LEN 15

// What became of the program, one digit of the report. From PROGRAM_RUNNING
// on it is that plus the anim_status_t of the last frame.
enum {
	PROGRAM_NONE,      // nothing stored
	PROGRAM_RECEIVING, // an upload is under way
	PROGRAM_WAITING,   // stored, but the player has not run it since
	PROGRAM_RUNNING,
	PROGRAM_FAILED = 7, // the upload did not match its checksum or the flash refused it
};

// Handles one 17 byte program packet and returns an ATT status
uint8_t program_receive(const uint8_t *packet);

// The stored program, to be used in place, or NULL if there is none
const uint8_t *program_stored(uint32_t *len);

// A program is proven once it has run for a while without failing. Only then
// does it start by itself after a reset: one that crashes the badge on every
// start would otherwise keep it from ever being replaced.
int program_proven(void);
void program_set_proven(void);

// Writes PROGRAM_REPORT_LEN characters: "P1", the digit above, the bytes
// received by the current upload (4 hex digits) and the CRC-32 of the program
// that is stored or being received (8 hex digits)
void program_report(uint8_t *out);

// Provided by the player. The first is called whenever the stored program
// appears, disappears or is about to be overwritten.
void player_program_changed(void);
uint8_t player_program_stage(void);

#endif /* __PROGRAM_H__ */
