#ifndef __BLE_SETUP_H__
#define __BLE_SETUP_H__

void tmos_clockInit(void);
void ble_hardwareInit(void);
void peripheral_init(void);

void ble_enable_advertise();
void ble_disable_advertise();

// Opens pairing for new devices, or closes it if it is open.
// Safe to call from an interrupt
void ble_pairing_button(void);
// Closes pairing. Returns false if it was not open. Safe to call from an interrupt
int ble_cancel_pairing(void);
// Forgets all bonds. Returns false and does nothing unless pairing is open.
// Safe to call from an interrupt
int ble_forget_bonds(void);
// Announces that KEY2 is about to start the bootloader, or goes back to the
// pairing state. Not safe to call from an interrupt
void ble_bootloader_notice(int on);

#endif /* __BLE_SETUP_H__ */
