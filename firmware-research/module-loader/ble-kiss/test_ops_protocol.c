#include "ops_protocol.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

struct fake_radio {
    unsigned busy, unavailable, replies, length, set_calls;
    uint8_t reply[4 + 2 * H9_OPS_INFO_BYTES];
    uint8_t pin[H9_OPS_PIN_MAX];
    unsigned pin_length;
};

static int enqueue(void *context, const uint8_t *payload, unsigned length)
{
    struct fake_radio *radio = context;
    if (radio->busy) return 0;
    assert(length <= sizeof radio->reply);
    memcpy(radio->reply, payload, length);
    radio->length = length;
    ++radio->replies;
    return 1;
}

static int info(void *context, uint8_t bytes[H9_OPS_INFO_BYTES])
{
    if (((struct fake_radio *)context)->unavailable) return 0;
    for (unsigned i = 0; i < H9_OPS_INFO_BYTES; ++i) bytes[i] = (uint8_t)(i + 177u);
    return 1;
}

static int watchdog(void *context, struct h9_ops_watchdog *status)
{
    if (((struct fake_radio *)context)->unavailable) return 0;
    *status = (struct h9_ops_watchdog){ 3, 0xa1, 7, 1, 0x12345678 };
    return 1;
}

static int pin_configured(void *context)
{
    struct fake_radio *radio = context;
    return radio->unavailable ? -1 : radio->pin_length > 0;
}

static int set_pin(void *context, const uint8_t *pin, unsigned length)
{
    struct fake_radio *radio = context;
    ++radio->set_calls;
    if (radio->unavailable) return 0;
    assert(length >= H9_OPS_PIN_MIN && length <= H9_OPS_PIN_MAX);
    memcpy(radio->pin, pin, length);
    radio->pin_length = length;
    return 1;
}

static int verify_pin(void *context, const uint8_t *pin, unsigned length)
{
    struct fake_radio *radio = context;
    return radio->unavailable ? -1 : radio->pin_length == length && !memcmp(radio->pin, pin, length);
}

static struct h9_ops_io mock_io(struct fake_radio *radio)
{
    return (struct h9_ops_io){ .context = radio, .reply = enqueue, .radio_info = info,
        .watchdog = watchdog, .pin_configured = pin_configured, .set_pin = set_pin, .verify_pin = verify_pin };
}

static enum h9_ops_result hardware(struct h9_ops_state *state, const struct h9_ops_io *io,
                                   const char *command, uint32_t ticks)
{
    return h9_ops_command(state, io, 0x06, (const uint8_t *)command, (unsigned)strlen(command), ticks);
}

static void expect_reply(const struct fake_radio *radio, const char *expected)
{
    assert(radio->length == strlen(expected));
    assert(!memcmp(radio->reply, expected, radio->length));
}

static void test_queries(void)
{
    struct fake_radio radio = {0};
    const struct h9_ops_io io = mock_io(&radio);
    struct h9_ops_state state;
    h9_ops_init(&state);

    assert(hardware(&state, &io, "H9I?x", 0) == H9_OPS_UNHANDLED);
    assert(hardware(&state, &io, "H9P?", 0) == H9_OPS_UNHANDLED);
    assert(!radio.replies);
    radio.busy = 1;
    assert(hardware(&state, &io, "H9I?", 0) == H9_OPS_BUSY);
    radio.busy = 0;
    assert(hardware(&state, &io, "H9I?", 0) == H9_OPS_HANDLED);
    assert(radio.replies == 1 && radio.length == 210 && !memcmp(radio.reply, "H9PI", 4));
    for (unsigned i = 0; i < H9_OPS_INFO_BYTES; ++i) {
        char expected[3];
        snprintf(expected, sizeof expected, "%02X", (i + 177u) & 0xffu);
        assert(!memcmp(radio.reply + 4 + 2 * i, expected, 2));
    }
    assert(hardware(&state, &io, "H9W?", 0) == H9_OPS_HANDLED);
    expect_reply(&radio, "H9PW03A1070178563412");
    radio.unavailable = 1;
    assert(hardware(&state, &io, "H9W?", 0) == H9_OPS_HANDLED);
    assert(hardware(&state, &io, "H9I?", 0) == H9_OPS_HANDLED);
    assert(radio.replies == 2);
}

static void test_delay(void)
{
    struct fake_radio radio = {0};
    const struct h9_ops_io io = mock_io(&radio);
    struct h9_ops_state state;
    h9_ops_init(&state);
    const uint8_t data[] = {255, 0};
    assert(state.tx_delay_ms == H9_OPS_RADIO_TX_DELAY);
    assert(h9_ops_command(&state, &io, 0x11, data, 1, 0) == H9_OPS_UNHANDLED);
    assert(h9_ops_command(&state, &io, 0x01, data, 2, 0) == H9_OPS_UNHANDLED);
    assert(state.tx_delay_ms == H9_OPS_RADIO_TX_DELAY);
    assert(h9_ops_command(&state, &io, 0x01, data, 1, 0) == H9_OPS_HANDLED);
    h9_ops_link_reset(&state);
    assert(state.tx_delay_ms == 2550);
    assert(h9_ops_command(&state, &io, 0x01, data + 1, 1, 0) == H9_OPS_HANDLED);
    assert(state.tx_delay_ms == 0 && !radio.replies);
}

static void test_provision(void)
{
    struct fake_radio radio = {0};
    const struct h9_ops_io io = mock_io(&radio);
    struct h9_ops_state state;
    h9_ops_init(&state);
    assert(h9_ops_authorize_tx(&state, &io) == H9_OPS_TX_ALLOW);
    assert(hardware(&state, &io, "H9PS1234", 14) == H9_OPS_HANDLED);
    expect_reply(&radio, "H9PRW");
    assert(!radio.set_calls);

    const uint32_t started = UINT32_MAX - 1999u;
    h9_ops_enable_pin_setup(&state, started);
    assert(hardware(&state, &io, "H9PS1234", started + 6001u) == H9_OPS_HANDLED);
    expect_reply(&radio, "H9PRW");
    h9_ops_enable_pin_setup(&state, started);
    assert(hardware(&state, &io, "H9PSabc", started + 50u) == H9_OPS_HANDLED);
    expect_reply(&radio, "H9PRB");
    assert(hardware(&state, &io, "H9PSa cd", started + 50u) == H9_OPS_HANDLED);
    expect_reply(&radio, "H9PRB");
    assert(hardware(&state, &io, "H9PS123456789", started + 50u) == H9_OPS_HANDLED);
    expect_reply(&radio, "H9PRB");

    radio.unavailable = 1;
    assert(hardware(&state, &io, "H9PS1234", started + 51u) == H9_OPS_HANDLED);
    expect_reply(&radio, "H9PRW");
    assert(!radio.pin_length && radio.set_calls == 1);
    radio.unavailable = 0;
    radio.busy = 1;
    assert(hardware(&state, &io, "H9PS%+=!aA@~", started + 6000u) == H9_OPS_BUSY);
    assert(hardware(&state, &io, "H9PS%+=!aA@~", started + 6001u) == H9_OPS_BUSY);
    assert(radio.set_calls == 2 && radio.pin_length == 8);
    radio.busy = 0;
    assert(hardware(&state, &io, "H9PS%+=!aA@~", started + 6002u) == H9_OPS_HANDLED);
    expect_reply(&radio, "H9PRK");
    assert(radio.set_calls == 2);
    assert(hardware(&state, &io, "H9PS9999", started + 6003u) == H9_OPS_HANDLED);
    expect_reply(&radio, "H9PRW");
    assert(h9_ops_authorize_tx(&state, &io) == H9_OPS_TX_DENY);
    expect_reply(&radio, "H9PRL");
}

static void test_unlock(void)
{
    struct fake_radio radio = { .pin = {'1', '2', '3', '4'}, .pin_length = 4 };
    const struct h9_ops_io io = mock_io(&radio);
    struct h9_ops_state state;
    h9_ops_init(&state);
    radio.busy = 1;
    assert(h9_ops_authorize_tx(&state, &io) == H9_OPS_TX_BUSY);
    assert(hardware(&state, &io, "H9PU9999", 0) == H9_OPS_BUSY);
    assert(hardware(&state, &io, "H9PU9999", 0) == H9_OPS_BUSY);
    assert(state.failures == 1);
    radio.busy = 0;
    assert(hardware(&state, &io, "H9PU9999", 0) == H9_OPS_HANDLED);
    expect_reply(&radio, "H9PRB");

    assert(hardware(&state, &io, "H9PU1234", 0) == H9_OPS_HANDLED);
    assert(radio.replies == 1 && state.failures == 0);
    assert(h9_ops_authorize_tx(&state, &io) == H9_OPS_TX_ALLOW);
    assert(h9_ops_authorize_tx(&state, &io) == H9_OPS_TX_ALLOW); /* native TX retry */
    h9_ops_consume_tx(&state);
    assert(h9_ops_authorize_tx(&state, &io) == H9_OPS_TX_DENY);
    expect_reply(&radio, "H9PRL");

    for (unsigned i = 0; i < 5; ++i) {
        assert(hardware(&state, &io, "H9PU9999", i) == H9_OPS_HANDLED);
        expect_reply(&radio, "H9PRB");
    }
    h9_ops_link_reset(&state);
    assert(hardware(&state, &io, "H9PU1234", 6) == H9_OPS_HANDLED);
    expect_reply(&radio, "H9PRX");
    assert(h9_ops_authorize_tx(&state, &io) == H9_OPS_TX_DENY);
    h9_ops_enable_pin_setup(&state, 7);
    assert(hardware(&state, &io, "H9PU1234", 8) == H9_OPS_HANDLED);
    assert(h9_ops_authorize_tx(&state, &io) == H9_OPS_TX_ALLOW);
    h9_ops_link_reset(&state);
    assert(h9_ops_authorize_tx(&state, &io) == H9_OPS_TX_DENY);
    radio.unavailable = 1;
    assert(hardware(&state, &io, "H9PU1234", 9) == H9_OPS_HANDLED);
    expect_reply(&radio, "H9PRL");
    assert(state.failures == 0 && h9_ops_authorize_tx(&state, &io) == H9_OPS_TX_DENY);
}

int main(void)
{
    test_queries();
    test_delay();
    test_provision();
    test_unlock();
    puts("H9 OPS hardware commands and PIN state passed.");
}
