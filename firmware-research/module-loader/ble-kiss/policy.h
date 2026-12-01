#ifndef H9_BLE_KISS_POLICY_H
#define H9_BLE_KISS_POLICY_H

#include <stdint.h>

/* The stock timer runs at 100 Hz. Keep recovery decisions independent of
 * ATT packet boundaries and let the native adapter own the BLE calls. */
struct h9_ble_watchdog {
    uint32_t since;
    uint16_t handle;
    uint8_t phase, restarts, last_state;
};

enum h9_ble_recovery { H9_BLE_HEALTHY, H9_BLE_ADVERTISE, H9_BLE_DISCONNECT, H9_BLE_RESTART_STALE };
enum { H9_BLE_WATCH_DISCONNECT_WAIT = 3 };

enum h9_ble_recovery h9_ble_watch(struct h9_ble_watchdog *, uint32_t now,
                                 unsigned enabled, unsigned programming,
                                 uint16_t handle, uint8_t state,
                                 unsigned subscribed, unsigned send_stalls);

/* Packet body and FCS are sent LSB first. Allow exact HDLC bit stuffing
 * plus the stock modem's startup, flags, UART and transmitter settling. */
unsigned h9_packet_airtime_ms(const uint8_t *frame, unsigned length);
unsigned h9_packet_prekey_ms(unsigned requested_ms);

#endif
