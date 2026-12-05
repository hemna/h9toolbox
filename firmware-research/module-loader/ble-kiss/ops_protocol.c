#include "ops_protocol.h"

enum { KISS_TX_DELAY = 0x01, KISS_SET_HARDWARE = 0x06 };

void h9_ops_init(struct h9_ops_state *state)
{
    *state = (struct h9_ops_state){ .tx_delay_ms = H9_OPS_RADIO_TX_DELAY };
}

void h9_ops_link_reset(struct h9_ops_state *state)
{
    state->setup_open = state->unlocked = state->pending_reply = 0;
}

void h9_ops_enable_pin_setup(struct h9_ops_state *state, uint32_t ticks)
{
    state->setup_started = ticks;
    state->setup_open = 1;
    state->unlocked = state->failures = 0;
}

static enum h9_ops_result reply(const struct h9_ops_io *io, const uint8_t *payload,
                                unsigned length)
{
    return !io->reply || io->reply(io->context, payload, length) > 0 ? H9_OPS_HANDLED : H9_OPS_BUSY;
}

static enum h9_ops_result pin_reply(const struct h9_ops_io *io, uint8_t code)
{
    uint8_t payload[] = { 'H', '9', 'P', 'R', code };
    return reply(io, payload, sizeof payload);
}

static enum h9_ops_result flush_pin_reply(struct h9_ops_state *state, const struct h9_ops_io *io)
{
    if (pin_reply(io, state->pending_reply) == H9_OPS_BUSY) return H9_OPS_BUSY;
    state->pending_reply = 0;
    return H9_OPS_HANDLED;
}

static uint8_t hex_digit(unsigned value)
{
    return (uint8_t)(value < 10 ? '0' + value : 'A' + value - 10);
}

/* Expand in place from the end so the snapshot and response share storage. */
static enum h9_ops_result reply_hex(const struct h9_ops_io *io, uint8_t type,
                                    uint8_t *data, unsigned count)
{
    data[0] = 'H'; data[1] = '9'; data[2] = 'P'; data[3] = type;
    for (unsigned i = count; i;) {
        --i;
        unsigned byte = data[4 + i];
        data[4 + 2 * i] = hex_digit(byte >> 4);
        data[5 + 2 * i] = hex_digit(byte & 15u);
    }
    return reply(io, data, 4 + 2 * count);
}

static enum h9_ops_result radio_info(const struct h9_ops_io *io)
{
    uint8_t data[4 + 2 * H9_OPS_INFO_BYTES];
    if (!io->radio_info || io->radio_info(io->context, data + 4) <= 0) return H9_OPS_HANDLED;
    return reply_hex(io, 'I', data, H9_OPS_INFO_BYTES);
}

static enum h9_ops_result watchdog(const struct h9_ops_io *io)
{
    struct h9_ops_watchdog status;
    if (!io->watchdog || io->watchdog(io->context, &status) <= 0) return H9_OPS_HANDLED;
    uint8_t data[20] = { 0, 0, 0, 0, status.restarts, status.last_state, status.stalls, status.stage };
    for (unsigned i = 0; i < 4; ++i) data[8 + i] = (uint8_t)(status.ticks >> (8u * i));
    return reply_hex(io, 'W', data, 8);
}

static int valid_pin(const uint8_t *pin, unsigned length)
{
    if (length < H9_OPS_PIN_MIN || length > H9_OPS_PIN_MAX) return 0;
    for (unsigned i = 0; i < length; ++i)
        if (pin[i] < 0x21 || pin[i] > 0x7e) return 0;
    return 1;
}

static uint8_t set_pin(struct h9_ops_state *state, const struct h9_ops_io *io,
                       const uint8_t *pin, unsigned length, uint32_t ticks)
{
    if (ticks - state->setup_started > H9_OPS_SETUP_TICKS) state->setup_open = 0;
    if (!state->setup_open || !io->pin_configured || !io->set_pin || !io->verify_pin ||
        io->set_pin(io->context, pin, length) <= 0) return 'W';

    state->setup_open = state->unlocked = state->failures = 0;
    return 'K';
}

static uint8_t unlock(struct h9_ops_state *state, const struct h9_ops_io *io,
                      const uint8_t *pin, unsigned length)
{
    state->unlocked = 0;
    if (state->failures >= H9_OPS_PIN_TRIES) return 'X';
    if (!io->verify_pin) return 'L';
    int match = io->verify_pin(io->context, pin, length);
    if (match > 0) {
        state->failures = 0;
        state->unlocked = 1;
        return 0;
    }
    if (match < 0) return 'L';
    ++state->failures;
    return 'B';
}

enum h9_ops_result h9_ops_command(struct h9_ops_state *state, const struct h9_ops_io *io,
                                 uint8_t command, const uint8_t *data, unsigned length, uint32_t ticks)
{
    if (state->pending_reply) return flush_pin_reply(state, io);
    if (command == KISS_TX_DELAY && length == 1) {
        state->tx_delay_ms = (uint16_t)(data[0] * 10u);
        return H9_OPS_HANDLED;
    }
    if (command != KISS_SET_HARDWARE || length < 4 || data[0] != 'H' || data[1] != '9')
        return H9_OPS_UNHANDLED;

    if (length == 4 && data[3] == '?') {
        if (data[2] == 'I') return radio_info(io);
        if (data[2] == 'W') return watchdog(io);
    }
    if (data[2] != 'P' || (data[3] != 'S' && data[3] != 'U')) return H9_OPS_UNHANDLED;

    unsigned set = data[3] == 'S';
    const uint8_t *pin = data + 4;
    unsigned pin_length = length - 4;
    if (!valid_pin(pin, pin_length)) {
        if (!set) state->unlocked = 0;
        state->pending_reply = 'B';
    } else {
        state->pending_reply = set ? set_pin(state, io, pin, pin_length, ticks)
                                   : unlock(state, io, pin, pin_length);
    }
    return state->pending_reply ? flush_pin_reply(state, io) : H9_OPS_HANDLED;
}

enum h9_ops_tx_result h9_ops_authorize_tx(const struct h9_ops_state *state,
                                         const struct h9_ops_io *io)
{
    int configured = io->pin_configured ? io->pin_configured(io->context) : 0;
    if (!configured || (configured > 0 && state->unlocked)) return H9_OPS_TX_ALLOW;
    return pin_reply(io, 'L') == H9_OPS_BUSY ? H9_OPS_TX_BUSY : H9_OPS_TX_DENY;
}

void h9_ops_consume_tx(struct h9_ops_state *state)
{
    state->unlocked = 0;
}

int h9_ops_unlocked(const struct h9_ops_state *state)
{
    return state->unlocked;
}
