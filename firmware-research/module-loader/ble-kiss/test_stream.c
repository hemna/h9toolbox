#include "stream.h"

#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

enum { FEND = 0xc0, FESC = 0xdb, TFEND = 0xdc, TFESC = 0xdd };

struct received {
    struct h9_kiss_frame frame;
    enum h9_kiss_sink_result result;
    unsigned calls;
};

static enum h9_kiss_sink_result sink(void *context, uint8_t command, const uint8_t *bytes,
                                    unsigned length)
{
    struct received *out = context;
    out->frame.command = command;
    assert(length <= sizeof out->frame.payload);
    out->frame.length = (uint16_t)length;
    memcpy(out->frame.payload, bytes, length);
    ++out->calls;
    return out->result;
}

static void read_frame(struct h9_kiss_stream *stream, struct received *out, unsigned command,
                       const uint8_t *bytes, unsigned length)
{
    assert(h9_kiss_stream_dispatch(stream, out, sink) == H9_KISS_PROGRESS);
    assert(out->frame.command == command && out->frame.length == length);
    assert(!memcmp(out->frame.payload, bytes, length));
}

static unsigned frame_bytes(uint8_t *wire, unsigned command, const uint8_t *data, unsigned length)
{
    unsigned size = 0;
    wire[size++] = FEND;
    wire[size++] = (uint8_t)command;
    for (unsigned i = 0; i < length; ++i) {
        if (data[i] == FEND || data[i] == FESC) {
            wire[size++] = FESC;
            wire[size++] = data[i] == FEND ? TFEND : TFESC;
        } else {
            wire[size++] = data[i];
        }
    }
    wire[size++] = FEND;
    return size;
}

static void feed_frame(struct h9_kiss_stream *stream, unsigned command,
                       const uint8_t *data, unsigned length)
{
    uint8_t wire[2 * (H9_KISS_MAX_AX25 + 1) + 3];
    assert(length <= H9_KISS_MAX_AX25 + 1u);
    unsigned size = frame_bytes(wire, command, data, length);
    for (unsigned offset = 0; offset < size; offset += H9_KISS_NOTIFY_DEFAULT) {
        unsigned count = size - offset;
        if (count > H9_KISS_NOTIFY_DEFAULT) count = H9_KISS_NOTIFY_DEFAULT;
        h9_kiss_stream_receive(stream, wire + offset, count);
    }
}

static void packet(uint8_t *data, unsigned length)
{
    memset(data, 'X', length);
    data[13] = 0x61;
}

static void fragmented_and_coalesced(void)
{
    uint8_t raw[20];
    packet(raw, sizeof raw);
    raw[17] = FEND;
    raw[18] = FESC;
    const uint8_t control[] = { FESC, FEND, 4 };
    uint8_t wire[64];
    unsigned data_size = frame_bytes(wire, H9_KISS_DATA, raw, sizeof raw);
    unsigned size = data_size + frame_bytes(wire + data_size, H9_KISS_SET_HARDWARE,
                                            control, sizeof control);
    for (unsigned split = 0; split < size; ++split) {
        struct h9_kiss_stream stream;
        struct received out = { 0 };
        h9_kiss_stream_reset(&stream);
        h9_kiss_stream_receive(&stream, wire, split);
        if (split < data_size)
            assert(h9_kiss_stream_dispatch(&stream, &out, sink) == H9_KISS_IDLE);
        h9_kiss_stream_receive(&stream, wire + split, size - split);
        out.result = H9_KISS_BUSY;
        assert(h9_kiss_stream_dispatch(&stream, &out, sink) == H9_KISS_BLOCKED);
        assert(out.calls == 1 && out.frame.command == H9_KISS_DATA);
        out.result = H9_KISS_ACCEPT;
        read_frame(&stream, &out, H9_KISS_DATA, raw, sizeof raw);
        read_frame(&stream, &out, H9_KISS_SET_HARDWARE, control, sizeof control);
        assert(h9_kiss_stream_dispatch(&stream, &out, sink) == H9_KISS_IDLE);
        assert(out.calls == 3 && stream.malformed == 0);
    }
}

static void malformed_and_length_limits(void)
{
    struct h9_kiss_stream stream;
    struct received out = { 0 };
    h9_kiss_stream_reset(&stream);
    const uint8_t malformed[] = { 0x06, 0xff, FEND, FEND, 0x10, 0x42, FEND,
                                  0x06, FESC, 0x42, FEND, 0x06, FESC, FEND,
                                  0x01, FEND, 0x01, 7, 8, FEND, 0x01, 41, FEND };
    h9_kiss_stream_receive(&stream, malformed, sizeof malformed);
    const uint8_t delay = 41;
    read_frame(&stream, &out, H9_KISS_TXDELAY, &delay, 1);
    assert(stream.malformed == 5);

    uint8_t raw[H9_KISS_MAX_AX25 + 1];
    packet(raw, sizeof raw);
    feed_frame(&stream, H9_KISS_DATA, raw, H9_KISS_MAX_AX25 + 1);
    raw[6] |= 1;
    feed_frame(&stream, H9_KISS_DATA, raw, H9_KISS_MIN_AX25);
    raw[6] &= (uint8_t)~1u;
    feed_frame(&stream, H9_KISS_DATA, raw, H9_KISS_MIN_AX25 - 1);
    raw[13] &= (uint8_t)~1u;
    raw[69] |= 1;
    feed_frame(&stream, H9_KISS_DATA, raw, 70); /* Missing control byte. */
    feed_frame(&stream, H9_KISS_DATA, raw, 71); /* Eight digipeaters. */
    read_frame(&stream, &out, H9_KISS_DATA, raw, 71);
    raw[69] &= (uint8_t)~1u;
    raw[76] |= 1;
    feed_frame(&stream, H9_KISS_DATA, raw, 78); /* A ninth address does not fit. */
    assert(h9_kiss_stream_dispatch(&stream, &out, sink) == H9_KISS_IDLE);
    assert(stream.malformed == 10);

    feed_frame(&stream, H9_KISS_SET_HARDWARE, raw, H9_KISS_MAX_HARDWARE + 1);
    feed_frame(&stream, H9_KISS_SET_HARDWARE, raw, H9_KISS_MAX_HARDWARE);
    read_frame(&stream, &out, H9_KISS_SET_HARDWARE, raw, H9_KISS_MAX_HARDWARE);
    assert(stream.malformed == 11);
}

static void modem_burst_at_default_mtu(void)
{
    struct h9_kiss_stream stream;
    struct received out = { 0 };
    h9_kiss_stream_reset(&stream);
    uint8_t raw[329];
    packet(raw, sizeof raw);
    raw[13] &= (uint8_t)~1u;
    raw[69] |= 1; /* Eight digipeaters. */
    raw[70] = 3;
    raw[71] = 0xf0;
    /* 329 raw bytes, 173 escapes and 9 envelope bytes fit in 511 bytes. */
    for (unsigned i = 72; i < 245; ++i) raw[i] = i & 1u ? FEND : FESC;

    uint8_t wire[512], kiss[2 * sizeof raw + 3];
    unsigned size = frame_bytes(kiss, H9_KISS_DATA, raw, sizeof raw);
    assert(size == 505);
    assert(h9_kiss_modem_encode(raw, sizeof raw, wire, sizeof wire) == 511);
    assert(!h9_kiss_modem_encode(raw, sizeof raw, wire, 510));
    for (unsigned i = 0; i < 4; ++i) assert(wire[i] == FEND);
    assert(!memcmp(wire + 4, kiss, size));
    assert(wire[509] == FEND && wire[510] == FEND);
    feed_frame(&stream, H9_KISS_DATA, raw, sizeof raw);
    read_frame(&stream, &out, H9_KISS_DATA, raw, sizeof raw);

    raw[245] = FESC; /* Same decoded length now needs 512 UART bytes. */
    assert(!h9_kiss_modem_encode(raw, sizeof raw, wire, sizeof wire));
    feed_frame(&stream, H9_KISS_DATA, raw, sizeof raw);
    assert(h9_kiss_stream_dispatch(&stream, &out, sink) == H9_KISS_IDLE);
    assert(stream.malformed == 1);

    /* A shorter frame can be valid even when its UART burst exceeds 255. */
    memset(raw + 72, 'X', sizeof raw - 72);
    assert(h9_kiss_modem_encode(raw, 247, wire, sizeof wire) == 256);
    feed_frame(&stream, H9_KISS_DATA, raw, 247);
    read_frame(&stream, &out, H9_KISS_DATA, raw, 247);
}

static void input_overflow_and_resync(void)
{
    struct h9_kiss_stream stream;
    struct received out = { 0 };
    h9_kiss_stream_reset(&stream);
    const uint8_t first = 1, second = 2, third = 3;
    feed_frame(&stream, H9_KISS_SET_HARDWARE, &first, 1);
    feed_frame(&stream, H9_KISS_SET_HARDWARE, &second, 1);
    const uint8_t split[] = { FEND, H9_KISS_SET_HARDWARE, third, FEND };
    h9_kiss_stream_receive(&stream, split, 2);
    read_frame(&stream, &out, H9_KISS_SET_HARDWARE, &first, 1);
    h9_kiss_stream_receive(&stream, split + 2, 2);
    assert(stream.incoming_full == 1);

    h9_kiss_stream_receive(&stream, split, 3);
    read_frame(&stream, &out, H9_KISS_SET_HARDWARE, &second, 1);
    h9_kiss_stream_receive(&stream, split + 3, 1);
    read_frame(&stream, &out, H9_KISS_SET_HARDWARE, &third, 1);

    feed_frame(&stream, H9_KISS_SET_HARDWARE, &first, 1);
    h9_kiss_stream_receive(&stream, split, 3);
    h9_kiss_stream_resync(&stream);
    h9_kiss_stream_receive(&stream, split + 3, 1);
    read_frame(&stream, &out, H9_KISS_SET_HARDWARE, &first, 1);
    assert(h9_kiss_stream_dispatch(&stream, &out, sink) == H9_KISS_IDLE);
    feed_frame(&stream, H9_KISS_SET_HARDWARE, &third, 1);
    out.result = H9_KISS_DROP;
    assert(h9_kiss_stream_dispatch(&stream, &out, sink) == H9_KISS_PROGRESS);
    assert(stream.rejected == 1 && h9_kiss_stream_dispatch(&stream, &out, sink) == H9_KISS_IDLE);
}

struct notifications {
    uint8_t data[2 * H9_KISS_MAX_AX25 + 30];
    uint8_t attempted[H9_KISS_NOTIFY_MAX];
    unsigned size, attempted_size, maximum, accept;
};

static int notify(void *context, const uint8_t *bytes, unsigned length)
{
    struct notifications *out = context;
    assert(length && length <= out->maximum);
    out->attempted_size = length;
    memcpy(out->attempted, bytes, length);
    if (!out->accept) return 0;
    assert(out->size + length <= sizeof out->data);
    memcpy(out->data + out->size, bytes, length);
    out->size += length;
    return 1;
}

static void outgoing_retry_and_limits(void)
{
    struct h9_kiss_stream stream;
    struct notifications out = { .maximum = H9_KISS_NOTIFY_DEFAULT };
    h9_kiss_stream_reset(&stream);
    assert(h9_kiss_stream_notify(&stream, 0, &out, notify) == H9_KISS_IDLE);
    assert(!out.attempted_size && !stream.notify_failures && !stream.notify_streak);
    uint8_t raw[H9_KISS_MAX_AX25 + 1];
    packet(raw, sizeof raw);
    memset(raw + 17, FEND, sizeof raw - 17);
    raw[18] = FESC;
    const uint8_t reply[] = { 8, FEND, FESC };
    assert(!h9_kiss_stream_send(&stream, H9_KISS_DATA, raw, sizeof raw));
    assert(!h9_kiss_stream_send(&stream, H9_KISS_DATA, raw, H9_KISS_MIN_AX25 - 1));
    assert(!h9_kiss_stream_send(&stream, H9_KISS_TXDELAY, reply, sizeof reply));
    assert(h9_kiss_stream_send(&stream, H9_KISS_DATA, raw, H9_KISS_MAX_AX25));
    assert(h9_kiss_stream_send(&stream, H9_KISS_SET_HARDWARE, reply, sizeof reply));
    assert(!h9_kiss_stream_send(&stream, H9_KISS_SET_HARDWARE, reply, sizeof reply));
    assert(stream.outgoing_full == 1);
    assert(h9_kiss_stream_notify(&stream, 0, &out, notify) == H9_KISS_BLOCKED);
    assert(out.attempted_size == H9_KISS_NOTIFY_DEFAULT && !out.size);
    assert(out.attempted[H9_KISS_NOTIFY_DEFAULT - 1] == FESC);
    assert(stream.notify_failures == 1 && stream.notify_streak == 1);
    uint8_t attempt[H9_KISS_NOTIFY_DEFAULT];
    memcpy(attempt, out.attempted, sizeof attempt);
    out.accept = 1;
    assert(h9_kiss_stream_notify(&stream, 0, &out, notify) == H9_KISS_PROGRESS);
    assert(!memcmp(out.data, attempt, sizeof attempt));
    assert(stream.notify_failures == 1 && !stream.notify_streak);

    out.maximum = H9_KISS_NOTIFY_MAX;
    assert(h9_kiss_stream_notify(&stream, UINT_MAX, &out, notify) == H9_KISS_PROGRESS);
    assert(out.attempted_size == H9_KISS_NOTIFY_MAX && out.data[sizeof attempt] == TFEND);
    while (h9_kiss_stream_notify(&stream, UINT_MAX, &out, notify) == H9_KISS_PROGRESS) { }
    uint8_t expected[sizeof out.data];
    unsigned length = frame_bytes(expected, H9_KISS_DATA, raw, H9_KISS_MAX_AX25);
    /* RF has already received this frame. Its BLE encoding can exceed the TX UART burst. */
    assert(length > H9_KISS_MODEM_BURST);
    length += frame_bytes(expected + length, H9_KISS_SET_HARDWARE, reply, sizeof reply);
    assert(out.size == length && stream.notified_bytes == length);
    assert(!memcmp(out.data, expected, length));
}

static void control_frames(void)
{
    struct h9_kiss_stream stream;
    struct received out = { 0 };
    struct notifications tx = { .maximum = H9_KISS_NOTIFY_MAX, .accept = 1 };
    h9_kiss_stream_reset(&stream);
    uint8_t set[H9_KISS_MAX_CONTROL];
    memset(set, 0, sizeof set);
    set[0] = 1;
    feed_frame(&stream, H9_KISS_CONTROL, set, 2);
    read_frame(&stream, &out, H9_KISS_CONTROL, set, 2);
    feed_frame(&stream, H9_KISS_CONTROL, set, H9_KISS_MAX_CONTROL);
    read_frame(&stream, &out, H9_KISS_CONTROL, set, H9_KISS_MAX_CONTROL);
    feed_frame(&stream, H9_KISS_CONTROL, set, H9_KISS_MAX_CONTROL + 1);
    assert(h9_kiss_stream_dispatch(&stream, &out, sink) == H9_KISS_IDLE);
    assert(stream.malformed == 1 && stream.rejected == 0);
    assert(h9_kiss_stream_send(&stream, H9_KISS_CONTROL, set, H9_KISS_MAX_CONTROL));
    assert(!h9_kiss_stream_send(&stream, H9_KISS_CONTROL, set, H9_KISS_MAX_CONTROL + 1));
    while (h9_kiss_stream_notify(&stream, 0, &tx, notify) == H9_KISS_PROGRESS) { }
    uint8_t expected[64];
    unsigned length = frame_bytes(expected, H9_KISS_CONTROL, set, H9_KISS_MAX_CONTROL);
    assert(tx.size == length && !memcmp(tx.data, expected, length));
}

static void disconnect_clears_frames(void)
{
    struct h9_kiss_stream stream;
    struct received out = { 0 };
    struct notifications tx = { .maximum = 1, .accept = 1 };
    h9_kiss_stream_reset(&stream);
    const uint8_t pending = FEND;
    feed_frame(&stream, H9_KISS_SET_HARDWARE, &pending, 1);
    const uint8_t part[] = { FEND, H9_KISS_SET_HARDWARE, FESC, TFEND, FEND };
    h9_kiss_stream_receive(&stream, part, 3);
    assert(h9_kiss_stream_send(&stream, H9_KISS_SET_HARDWARE, &pending, 1));
    for (unsigned i = 0; i < 3; ++i)
        assert(h9_kiss_stream_notify(&stream, 1, &tx, notify) == H9_KISS_PROGRESS);
    assert(tx.data[2] == FESC);
    h9_kiss_stream_reset(&stream);
    h9_kiss_stream_receive(&stream, part + 3, 2);
    assert(h9_kiss_stream_dispatch(&stream, &out, sink) == H9_KISS_IDLE);
    assert(h9_kiss_stream_notify(&stream, 1, &tx, notify) == H9_KISS_IDLE);
    assert(!stream.notified_bytes && !stream.malformed);
    assert(h9_kiss_stream_send(&stream, H9_KISS_SET_HARDWARE, &pending, 1));
    assert(h9_kiss_stream_notify(&stream, 1, &tx, notify) == H9_KISS_PROGRESS);
    assert(tx.data[3] == FEND);
}

int main(void)
{
    fragmented_and_coalesced();
    malformed_and_length_limits();
    modem_burst_at_default_mtu();
    input_overflow_and_resync();
    outgoing_retry_and_limits();
    control_frames();
    disconnect_clears_frames();
    puts("BLE KISS framing, modem limits, queue pressure and reconnect passed.");
}
