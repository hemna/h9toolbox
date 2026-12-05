#ifndef H9_OPS_PROTOCOL_H
#define H9_OPS_PROTOCOL_H

#include <stdint.h>

enum {
    H9_OPS_INFO_BYTES = 103,
    H9_OPS_PIN_MIN = 4,
    H9_OPS_PIN_MAX = 8,
    H9_OPS_PIN_TRIES = 5,
    H9_OPS_SETUP_TICKS = 6000,
    H9_OPS_RADIO_TX_DELAY = UINT16_MAX
};

struct h9_ops_watchdog {
    uint8_t restarts, last_state, stalls, stage;
    uint32_t ticks; /* uptime in 100 Hz ticks */
};

struct h9_ops_io {
    void *context;
    /* Copy a SetHardware payload into the outgoing queue. Return 1 on
     * success or 0 to retry. */
    int (*reply)(void *, const uint8_t *, unsigned);
    /* Read the fixed byte layout consumed by H9 OPS RadioInfo.java.
     * Both queries return 1 for a complete snapshot or 0 when unavailable. */
    int (*radio_info)(void *, uint8_t out[H9_OPS_INFO_BYTES]);
    int (*watchdog)(void *, struct h9_ops_watchdog *);
    /* The PIN backend is optional. pin_configured/verify_pin return 1 for
     * yes, 0 for no, and -1 for an unavailable backend. Store and compare
     * within the backend so the protocol state never retains the PIN. */
    int (*pin_configured)(void *);
    int (*set_pin)(void *, const uint8_t *, unsigned); /* 1 after verified save */
    int (*verify_pin)(void *, const uint8_t *, unsigned);
};

struct h9_ops_state {
    uint32_t setup_started;
    uint16_t tx_delay_ms; /* H9_OPS_RADIO_TX_DELAY until the host supplies one */
    uint8_t setup_open, unlocked, failures, pending_reply;
};

enum h9_ops_result { H9_OPS_UNHANDLED, H9_OPS_HANDLED, H9_OPS_BUSY };
enum h9_ops_tx_result { H9_OPS_TX_DENY, H9_OPS_TX_ALLOW, H9_OPS_TX_BUSY };

void h9_ops_init(struct h9_ops_state *);
/* Clear one-link authorizations on disconnect. The failure count and TX
 * delay are radio-wide until locally reset or the radio reboots. */
void h9_ops_link_reset(struct h9_ops_state *);
/* Call only after an operator explicitly confirms PIN setup on the radio. */
void h9_ops_enable_pin_setup(struct h9_ops_state *, uint32_t ticks);

/* command is the full KISS port/command byte. While BUSY, retry the same
 * command before dispatching the next frame. ticks is the radio's 100 Hz tick. */
enum h9_ops_result h9_ops_command(struct h9_ops_state *, const struct h9_ops_io *,
                                 uint8_t command, const uint8_t *, unsigned, uint32_t ticks);

/* Check before handing a KISS data frame to the transmitter. If the native
 * transmitter is busy, retry without consuming the unlock. Otherwise call
 * h9_ops_consume_tx once after the authorized frame leaves the input queue. */
enum h9_ops_tx_result h9_ops_authorize_tx(const struct h9_ops_state *, const struct h9_ops_io *);
void h9_ops_consume_tx(struct h9_ops_state *);
/* Nonzero while this link holds the one-shot unlock. Other commands that write
 * the radio use the same authorization without consuming it. */
int h9_ops_unlocked(const struct h9_ops_state *);

#endif
