#include "control_protocol.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

struct fake_radio {
    struct h9_control_vfo stored;
    uint8_t reply[H9_CONTROL_GET_REPLY_BYTES];
    unsigned length, reads, applies, replies;
    uint8_t code;   /* what apply returns when it refuses */
    uint8_t busy, locked, unreadable;
};

static int enqueue(void *context, const uint8_t *data, unsigned length)
{
    struct fake_radio *radio = context;
    if (radio->busy) return 0;
    assert(length <= sizeof radio->reply);
    memcpy(radio->reply, data, length);
    radio->length = length;
    ++radio->replies;
    return 1;
}

static int read_vfo(void *context, struct h9_control_vfo *v)
{
    struct fake_radio *radio = context;
    if (radio->unreadable) return 0;
    uint8_t side = v->side;
    *v = radio->stored;
    v->side = side == H9_CONTROL_SIDE ? 1 : side;
    ++radio->reads;
    return 1;
}

/* The PIN gate lives here now, so the fake refuses from the same place. */
static uint8_t apply_vfo(void *context, struct h9_control_vfo *v)
{
    struct fake_radio *radio = context;
    if (radio->locked) return H9_CONTROL_LOCKED;
    ++radio->applies;
    if (radio->code) return radio->code;
    if (v->side == H9_CONTROL_SIDE) v->side = 1;
    radio->stored = *v;
    return H9_CONTROL_APPLIED;
}

static struct fake_radio radio;
static const struct h9_control_io io = { &radio, enqueue, read_vfo, apply_vfo };

static void reset(void)
{
    memset(&radio, 0, sizeof radio);
    radio.stored = (struct h9_control_vfo){
        .side = 0, .rx = 14550000u, .tx = 14550000u, .rx_tone = 0xffff, .tx_tone = 0xffff,
    };
}

static unsigned set(uint8_t *p, unsigned side, uint32_t rx, uint32_t tx, uint16_t rx_tone,
                    uint16_t tx_tone, unsigned direction, uint32_t offset)
{
    p[0] = H9_CONTROL_SET;
    p[1] = (uint8_t)side;
    h9_control_f10_write(rx, p + 2);
    if (tx) h9_control_f10_write(tx, p + 6);
    else memset(p + 6, 0xff, 4);
    p[10] = (uint8_t)rx_tone; p[11] = (uint8_t)(rx_tone >> 8);
    p[12] = (uint8_t)tx_tone; p[13] = (uint8_t)(tx_tone >> 8);
    p[14] = (uint8_t)direction;
    h9_control_f10_write(offset, p + 15);
    return H9_CONTROL_SET_BYTES;
}

static void expect_code(const char *what, uint8_t code)
{
    const uint8_t want[] = { H9_CONTROL_SET_REPLY, code };
    assert(radio.replies == 1 && radio.length == sizeof want &&
           !memcmp(radio.reply, want, sizeof want));
    radio.replies = 0;
    printf("  %s\n", what);
}

static void expect_record(const char *what, unsigned side, uint32_t rx, uint32_t tx,
                          uint16_t rx_tone, uint16_t tx_tone, unsigned direction,
                          uint32_t offset)
{
    uint8_t want[H9_CONTROL_GET_REPLY_BYTES];
    unsigned n = 0;
    want[n++] = H9_CONTROL_GET_REPLY;
    want[n++] = (uint8_t)side;
    h9_control_f10_write(rx, want + n); n += 4;
    h9_control_f10_write(tx, want + n); n += 4;
    want[n++] = (uint8_t)rx_tone; want[n++] = (uint8_t)(rx_tone >> 8);
    want[n++] = (uint8_t)tx_tone; want[n++] = (uint8_t)(tx_tone >> 8);
    want[n++] = (uint8_t)direction;
    h9_control_f10_write(offset, want + n); n += 4;
    assert(n == sizeof want);
    assert(radio.replies == 1 && radio.length == n && !memcmp(radio.reply, want, n));
    radio.replies = 0;
    printf("  %s\n", what);
}

static void test_get(void)
{
    reset();
    const uint8_t selected[] = { H9_CONTROL_GET, H9_CONTROL_SIDE };
    assert(h9_control_command(&io, selected, sizeof selected) == H9_CONTROL_HANDLED);
    expect_record("GET selected side", 1, 14550000u, 14550000u, 0xffff, 0xffff, 0, 0);

    radio.stored.direction = 1;
    radio.stored.offset = 600000u;
    radio.stored.tx = 14490000u;
    const uint8_t first[] = { H9_CONTROL_GET, 0 };
    assert(h9_control_command(&io, first, sizeof first) == H9_CONTROL_HANDLED);
    expect_record("GET one side with a shift", 0, 14550000u, 14490000u, 0xffff, 0xffff, 1,
                  600000u);

    radio.unreadable = 1;
    assert(h9_control_command(&io, first, sizeof first) == H9_CONTROL_HANDLED);
    assert(radio.replies == 0);

    const uint8_t wrong[] = { H9_CONTROL_GET, 2 };
    assert(h9_control_command(&io, wrong, sizeof wrong) == H9_CONTROL_UNHANDLED);
    const uint8_t short_frame[] = { H9_CONTROL_GET };
    assert(h9_control_command(&io, short_frame, sizeof short_frame) == H9_CONTROL_UNHANDLED);
    assert(radio.replies == 0);
}

static void test_simplex(void)
{
    uint8_t p[H9_CONTROL_SET_BYTES];
    reset();
    /* An empty TX field wins over the shift a client left in the frame. */
    assert(h9_control_command(&io, p, set(p, 0, 14652000u, 0, 0xffff, 0xffff, 2, 600000u)) ==
           H9_CONTROL_HANDLED);
    expect_code("SET simplex", H9_CONTROL_APPLIED);
    assert(radio.applies == 1 && radio.stored.direction == 0 && radio.stored.offset == 0);

    /* Zero is the other spelling of "no tone"; the record keeps 0xffff. */
    assert(h9_control_command(&io, p, set(p, H9_CONTROL_SIDE, 14652000u, 0, 0, 0, 0, 0)) ==
           H9_CONTROL_HANDLED);
    expect_code("SET selected side, tones off", H9_CONTROL_APPLIED);
    assert(radio.stored.rx_tone == 0xffff && radio.stored.tx_tone == 0xffff);
}

static void test_repeater(void)
{
    uint8_t p[H9_CONTROL_SET_BYTES];
    reset();
    assert(h9_control_command(&io, p, set(p, 1, 14760000u, 14700000u, 0x0670, 0x0670, 1, 60000u)) ==
           H9_CONTROL_HANDLED);
    expect_code("SET minus shift with CTCSS", H9_CONTROL_APPLIED);
    assert(radio.stored.offset == 60000u && radio.stored.rx_tone == 0x0670);

    assert(h9_control_command(&io, p, set(p, 0, 14550000u, 14590000u, 0xc023, 0x8023, 2, 40000u)) ==
           H9_CONTROL_HANDLED);
    expect_code("SET plus shift with DCS", H9_CONTROL_APPLIED);
    assert(radio.stored.offset == 40000u && radio.stored.tx_tone == 0x8023);
}

static void test_refusals(void)
{
    uint8_t p[H9_CONTROL_SET_BYTES];
    reset();
    assert(h9_control_command(&io, p, set(p, 3, 14652000u, 0, 0xffff, 0xffff, 0, 0)) ==
           H9_CONTROL_HANDLED);
    expect_code("bad side", H9_CONTROL_BAD_SIDE);

    assert(h9_control_command(&io, p, set(p, 0, 1000000u, 0, 0xffff, 0xffff, 0, 0)) ==
           H9_CONTROL_HANDLED);
    expect_code("frequency below the band", H9_CONTROL_BAD_FREQUENCY);

    assert(h9_control_command(&io, p, set(p, 0, 70000000u, 0, 0xffff, 0xffff, 0, 0)) ==
           H9_CONTROL_HANDLED);
    expect_code("frequency above the band", H9_CONTROL_BAD_FREQUENCY);

    set(p, 0, 14652000u, 0, 0xffff, 0xffff, 0, 0);
    p[2] = 0xab;   /* not BCD */
    assert(h9_control_command(&io, p, H9_CONTROL_SET_BYTES) == H9_CONTROL_HANDLED);
    expect_code("frequency that is not BCD", H9_CONTROL_BAD_FREQUENCY);

    assert(h9_control_command(&io, p, set(p, 0, 14652000u, 14652000u, 0x0001, 0xffff, 0, 0)) ==
           H9_CONTROL_HANDLED);
    expect_code("CTCSS outside the range", H9_CONTROL_BAD_TONE);

    assert(h9_control_command(&io, p, set(p, 0, 14652000u, 14652000u, 0x06a0, 0xffff, 0, 0)) ==
           H9_CONTROL_HANDLED);
    expect_code("CTCSS with a non-BCD digit", H9_CONTROL_BAD_TONE);

    assert(h9_control_command(&io, p, set(p, 0, 14652000u, 14652000u, 0xffff, 0x8028, 0, 0)) ==
           H9_CONTROL_HANDLED);
    expect_code("DCS digit that is not octal", H9_CONTROL_BAD_TONE);

    assert(h9_control_command(&io, p, set(p, 0, 14652000u, 14652000u, 0xffff, 0xffff, 3, 0)) ==
           H9_CONTROL_HANDLED);
    expect_code("unknown direction", H9_CONTROL_BAD_DIRECTION);

    assert(h9_control_command(&io, p, set(p, 0, 14652000u, 14652000u, 0xffff, 0xffff, 0, 600000u)) ==
           H9_CONTROL_HANDLED);
    expect_code("simplex with a shift", H9_CONTROL_BAD_DIRECTION);

    assert(h9_control_command(&io, p, set(p, 0, 14652000u, 14700000u, 0xffff, 0xffff, 0, 0)) ==
           H9_CONTROL_HANDLED);
    expect_code("simplex with a separate TX word", H9_CONTROL_BAD_DIRECTION);

    assert(h9_control_command(&io, p, set(p, 0, 14700000u, 14700000u, 0xffff, 0xffff, 2, 0)) ==
           H9_CONTROL_HANDLED);
    expect_code("a shift direction with no offset", H9_CONTROL_BAD_DIRECTION);

    assert(h9_control_command(&io, p, set(p, 0, 14700000u, 14760000u, 0xffff, 0xffff, 1, 60000u)) ==
           H9_CONTROL_HANDLED);
    expect_code("minus shift whose TX is on the other side", H9_CONTROL_BAD_DIRECTION);

    assert(radio.applies == 0 && radio.replies == 0);
}

static void test_authority(void)
{
    uint8_t p[H9_CONTROL_SET_BYTES];
    reset();
    radio.locked = 1;
    assert(h9_control_command(&io, p, set(p, 0, 14652000u, 0, 0xffff, 0xffff, 0, 0)) ==
           H9_CONTROL_HANDLED);
    expect_code("locked", H9_CONTROL_LOCKED);
    assert(radio.applies == 0);

    radio.locked = 0;
    radio.code = H9_CONTROL_WRITE_FAILED;
    assert(h9_control_command(&io, p, set(p, 0, 14652000u, 0, 0xffff, 0xffff, 0, 0)) ==
           H9_CONTROL_HANDLED);
    expect_code("write failed", H9_CONTROL_WRITE_FAILED);

    radio.code = H9_CONTROL_TRACKING;
    assert(h9_control_command(&io, p, set(p, 0, 14652000u, 0, 0xffff, 0xffff, 0, 0)) ==
           H9_CONTROL_HANDLED);
    expect_code("satellite tracker armed", H9_CONTROL_TRACKING);

    radio.code = H9_CONTROL_TX_ACTIVE;
    assert(h9_control_command(&io, p, set(p, 0, 14652000u, 0, 0xffff, 0xffff, 0, 0)) ==
           H9_CONTROL_HANDLED);
    expect_code("transmitting", H9_CONTROL_TX_ACTIVE);
}

/* A reply that cannot be queued must not be reported as applied. */
static void test_busy(void)
{
    uint8_t p[H9_CONTROL_SET_BYTES];
    reset();
    radio.busy = 1;
    assert(h9_control_command(&io, p, set(p, 0, 14652000u, 0, 0xffff, 0xffff, 0, 0)) ==
           H9_CONTROL_BUSY);
    assert(radio.replies == 0 && radio.length == 0);
    radio.busy = 0;
    assert(h9_control_command(&io, p, set(p, 0, 14652000u, 0, 0xffff, 0xffff, 0, 0)) ==
           H9_CONTROL_HANDLED);
    expect_code("reply after a full queue", H9_CONTROL_APPLIED);
}

int main(void)
{
    test_get();
    test_simplex();
    test_repeater();
    test_refusals();
    test_authority();
    test_busy();
    puts("Toolbox Control GET/SET, validation and PIN gating passed.");
    return 0;
}
