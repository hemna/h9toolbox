#include "policy.h"
#include <assert.h>
#include <string.h>

static void watcher(void)
{
    struct h9_ble_watchdog w = {0};
    uint32_t t = UINT32_MAX - 500;
    assert(h9_ble_watch(&w, t, 1, 0, 0, 5, 0, 0) == H9_BLE_HEALTHY);
    assert(h9_ble_watch(&w, t + 1499, 1, 0, 0, 5, 0, 0) == H9_BLE_HEALTHY);
    assert(h9_ble_watch(&w, t + 1500, 1, 0, 0, 5, 0, 0) == H9_BLE_ADVERTISE);
    assert(w.restarts == 1 && w.last_state == 5);

    assert(h9_ble_watch(&w, 1, 1, 0, 42, 33, 1, 0) == H9_BLE_HEALTHY);
    assert(h9_ble_watch(&w, 10, 1, 0, 42, 33, 1, 3) == H9_BLE_HEALTHY);
    assert(h9_ble_watch(&w, 209, 1, 0, 42, 33, 1, 3) == H9_BLE_HEALTHY);
    assert(h9_ble_watch(&w, 210, 1, 1, 42, 33, 1, 3) == H9_BLE_HEALTHY);
    assert(h9_ble_watch(&w, 300, 1, 0, 42, 33, 1, 4) == H9_BLE_HEALTHY);
    assert(h9_ble_watch(&w, 500, 1, 0, 42, 33, 1, 4) == H9_BLE_DISCONNECT);
    assert(h9_ble_watch(&w, 1999, 1, 0, 42, 4, 1, 0) == H9_BLE_HEALTHY);
    assert(h9_ble_watch(&w, 2000, 1, 0, 42, 4, 1, 0) == H9_BLE_RESTART_STALE);
    assert(w.restarts == 2 && w.last_state == 0x84);
    assert(h9_ble_watch(&w, 2001, 1, 0, 43, 33, 0, 100) == H9_BLE_HEALTHY);
    assert(h9_ble_watch(&w, 5000, 1, 0, 43, 33, 0, 100) == H9_BLE_HEALTHY);
    assert(h9_ble_watch(&w, 10000, 0, 0, 0, 5, 0, 0) == H9_BLE_HEALTHY);
}

static void airtime(void)
{
    uint8_t zeros[246] = {0}, ones[246];
    memset(ones, 0xff, sizeof ones);
    assert(h9_packet_airtime_ms(zeros, sizeof zeros) >= 2454);
    assert(h9_packet_airtime_ms(ones, sizeof ones) > h9_packet_airtime_ms(zeros, sizeof zeros));
    assert(h9_packet_airtime_ms(zeros, 16) >= h9_packet_airtime_ms(zeros, 15));
    assert(h9_packet_prekey_ms(0) == 0 && h9_packet_prekey_ms(500) == 0);
    assert(h9_packet_prekey_ms(501) == 1 && h9_packet_prekey_ms(1000) == 500);
}

int main(void)
{
    watcher();
    airtime();
    return 0;
}
