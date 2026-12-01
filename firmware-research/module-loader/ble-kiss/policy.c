#include "policy.h"

enum { OBSERVE, MISSING_ADV, NOTIFY_STALLED, DISCONNECT_WAIT = H9_BLE_WATCH_DISCONNECT_WAIT };
enum { ADV_STATE = 32, RECOVER_TICKS = 1500, STALL_TICKS = 200 };

static enum h9_ble_recovery recover(struct h9_ble_watchdog *w, uint32_t now,
                                    uint8_t state, enum h9_ble_recovery action)
{
    if (w->restarts != UINT8_MAX) ++w->restarts;
    w->last_state = action == H9_BLE_RESTART_STALE ? state | 0x80u : state;
    w->phase = MISSING_ADV;
    w->since = now;
    return action;
}

enum h9_ble_recovery h9_ble_watch(struct h9_ble_watchdog *w, uint32_t now,
                                 unsigned enabled, unsigned programming,
                                 uint16_t handle, uint8_t state,
                                 unsigned subscribed, unsigned send_stalls)
{
    if (w->handle != handle || !enabled || programming) {
        w->handle = handle;
        w->phase = OBSERVE;
    }
    if (!enabled || programming) return H9_BLE_HEALTHY;

    if (!handle) {
        if (state == ADV_STATE) w->phase = OBSERVE;
        else if (w->phase != MISSING_ADV) {
            w->phase = MISSING_ADV;
            w->since = now;
        } else if (now - w->since >= RECOVER_TICKS) {
            return recover(w, now, state, H9_BLE_ADVERTISE);
        }
        return H9_BLE_HEALTHY;
    }

    if (!subscribed) {
        w->phase = OBSERVE;
    } else if (w->phase == DISCONNECT_WAIT) {
        if (now - w->since >= RECOVER_TICKS)
            return recover(w, now, state, H9_BLE_RESTART_STALE);
    } else if (send_stalls < 3) {
        w->phase = OBSERVE;
    } else if (w->phase != NOTIFY_STALLED) {
        w->phase = NOTIFY_STALLED;
        w->since = now;
    } else if (now - w->since >= STALL_TICKS) {
        w->phase = DISCONNECT_WAIT;
        w->since = now;
        return H9_BLE_DISCONNECT;
    }
    return H9_BLE_HEALTHY;
}

static void count_byte(uint8_t byte, unsigned *bits, unsigned *ones)
{
    for (unsigned i = 0; i < 8; ++i) {
        ++*bits;
        if (!(byte & 1u)) *ones = 0;
        else if (++*ones == 5) {
            ++*bits;
            *ones = 0;
        }
        byte >>= 1;
    }
}

unsigned h9_packet_airtime_ms(const uint8_t *frame, unsigned length)
{
    unsigned bits = 0, ones = 0;
    uint16_t fcs = UINT16_MAX;
    for (unsigned i = 0; i < length; ++i) {
        fcs ^= frame[i];
        for (unsigned bit = 0; bit < 8; ++bit)
            fcs = (uint16_t)((fcs >> 1) ^ ((fcs & 1) ? 0x8408u : 0));
        count_byte(frame[i], &bits, &ones);
    }
    fcs = (uint16_t)~fcs;
    count_byte((uint8_t)fcs, &bits, &ones);
    count_byte((uint8_t)(fcs >> 8), &bits, &ones);
    return 800u + (bits * 5u + 5u) / 6u;
}

unsigned h9_packet_prekey_ms(unsigned requested_ms)
{
    /* The modem supplies the initial lead-in. Delay handing it the
     * packet if the client wants the radio keyed earlier than that. */
    return requested_ms > 500u ? requested_ms - 500u : 0;
}
