#ifndef H9_NATIVE_BLE_KISS_H
#define H9_NATIVE_BLE_KISS_H

#include <stdint.h>

/* Main-flash entry used only by the CRC-checked unified menu. */
#define H9_BLE_PIN_ENTRY 0x01EA5610u
#define H9_BLE_MENU_ENTRY (H9_BLE_PIN_ENTRY + 4u)
#define H9_USB_KISS_MENU_ENTRY (H9_BLE_PIN_ENTRY + 8u)
#define H9_BLE_CONTROL_RAM 0x29880u
#define H9_BLE_CONTROL_BYTES 0x80u

void h9_ble_allow_pin(void);
void h9_ble_tick(void);
void h9_ble_menu_poll(void);
void h9_ble_connected(unsigned handle);
unsigned h9_usb_kiss_mode(unsigned toggle);
unsigned h9_usb_kiss_ingress(const uint8_t *, unsigned, unsigned);
void h9_ble_att_write(const uint8_t *, unsigned);
int h9_ble_modem_frame(const uint8_t *, unsigned, void *);
unsigned h9_ble_packet_begin(const void *);
unsigned h9_ble_packet_airtime(void);

#endif
