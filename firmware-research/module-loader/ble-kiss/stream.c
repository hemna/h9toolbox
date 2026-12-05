#include "stream.h"

#include <stdbool.h>

enum { FEND = 0xc0, FESC = 0xdb, TFEND = 0xdc, TFESC = 0xdd };
enum { WAIT_FEND, WAIT_COMMAND, RECEIVE, ESCAPED };
enum { MODEM_FRAME_OVERHEAD = 9, LAST_ADDRESS_END = 69 };

static struct h9_kiss_frame *head(struct h9_kiss_queue *queue)
{
    return &queue->slot[queue->head];
}

static struct h9_kiss_frame *tail(struct h9_kiss_queue *queue)
{
    return &queue->slot[(queue->head + queue->count) % H9_KISS_SLOTS];
}

static void advance(struct h9_kiss_queue *queue)
{
    queue->head = (queue->head + 1u) % H9_KISS_SLOTS;
    --queue->count;
}

static int has_ax25_address_chain(const uint8_t *data, unsigned length)
{
    if (length < H9_KISS_MIN_AX25 || (data[6] & 1u)) return 0;
    for (unsigned last = 13; last <= LAST_ADDRESS_END && last + 1 < length; last += 7)
        if (data[last] & 1u) return 1;
    return 0;
}

static bool needs_escape(unsigned byte)
{
    return byte == FEND || byte == FESC;
}

static unsigned modem_size(const uint8_t *data, unsigned length)
{
    if (!data || length > H9_KISS_MAX_AX25 || !has_ax25_address_chain(data, length)) return 0;
    unsigned wire_bytes = length + MODEM_FRAME_OVERHEAD;
    for (unsigned i = 0; i < length; ++i)
        wire_bytes += needs_escape(data[i]);
    return wire_bytes <= H9_KISS_MODEM_BURST ? wire_bytes : 0;
}

unsigned h9_kiss_modem_encode(const uint8_t *data, unsigned length, uint8_t *wire, unsigned capacity)
{
    unsigned size = modem_size(data, length);
    if (!size || size > capacity) return 0;
    unsigned n = 0;
    while (n < 5) wire[n++] = FEND;
    wire[n++] = H9_KISS_DATA;
    for (unsigned i = 0; i < length; ++i) {
        uint8_t byte = data[i];
        if (needs_escape(byte)) {
            wire[n++] = FESC;
            byte = byte == FEND ? TFEND : TFESC;
        }
        wire[n++] = byte;
    }
    while (n < size) wire[n++] = FEND;
    return size;
}

void h9_kiss_stream_reset(struct h9_kiss_stream *stream)
{
    stream->incoming.head = stream->incoming.count = 0;
    stream->outgoing.head = stream->outgoing.count = 0;
    stream->receive_state = WAIT_FEND;
    stream->send_position = stream->send_escaped = 0;
    stream->malformed = stream->incoming_full = stream->outgoing_full = stream->rejected = 0;
    stream->notify_failures = stream->notify_streak = stream->notified_bytes = 0;
}

void h9_kiss_stream_resync(struct h9_kiss_stream *stream)
{
    stream->receive_state = WAIT_FEND;
}

static void discard(struct h9_kiss_stream *stream)
{
    stream->receive_state = WAIT_FEND;
    ++stream->malformed;
}

static unsigned input_limit(uint8_t command)
{
    switch (command) {
    case H9_KISS_DATA: return H9_KISS_MAX_AX25;
    case H9_KISS_TXDELAY: return 1;
    case H9_KISS_SET_HARDWARE: return H9_KISS_MAX_HARDWARE;
    case H9_KISS_CONTROL: return H9_KISS_MAX_CONTROL;
    default: return 0;
    }
}

static void begin_frame(struct h9_kiss_stream *stream, uint8_t command)
{
    if (!input_limit(command)) {
        discard(stream);
        return;
    }
    struct h9_kiss_queue *queue = &stream->incoming;
    if (queue->count == H9_KISS_SLOTS) {
        stream->receive_state = WAIT_FEND;
        ++stream->incoming_full;
        return;
    }
    struct h9_kiss_frame *frame = tail(queue);
    frame->command = command;
    frame->length = 0;
    stream->receive_state = RECEIVE;
}

static void finish_frame(struct h9_kiss_stream *stream)
{
    if (stream->receive_state == RECEIVE) {
        struct h9_kiss_frame *frame = tail(&stream->incoming);
        if (frame->length && (frame->command != H9_KISS_DATA || modem_size(frame->payload, frame->length)))
            ++stream->incoming.count;
        else
            ++stream->malformed;
    } else if (stream->receive_state == ESCAPED) {
        ++stream->malformed;
    }
    stream->receive_state = WAIT_COMMAND;
}

static void receive_byte(struct h9_kiss_stream *stream, uint8_t byte)
{
    if (byte == FEND) {
        finish_frame(stream);
        return;
    }
    switch (stream->receive_state) {
    case WAIT_FEND: return;
    case WAIT_COMMAND:
        begin_frame(stream, byte);
        return;
    case RECEIVE:
        if (byte == FESC) {
            stream->receive_state = ESCAPED;
            return;
        }
        break;
    case ESCAPED:
        if (byte == TFEND) byte = FEND;
        else if (byte == TFESC) byte = FESC;
        else {
            discard(stream);
            return;
        }
        stream->receive_state = RECEIVE;
        break;
    }
    struct h9_kiss_frame *frame = tail(&stream->incoming);
    if (frame->length == input_limit(frame->command)) {
        discard(stream);
        return;
    }
    frame->payload[frame->length++] = byte;
}

void h9_kiss_stream_receive(struct h9_kiss_stream *stream, const uint8_t *data, unsigned length)
{
    for (unsigned i = 0; i < length; ++i)
        receive_byte(stream, data[i]);
}

enum h9_kiss_work_result h9_kiss_stream_dispatch(struct h9_kiss_stream *stream, void *context,
                                                h9_kiss_sink sink)
{
    struct h9_kiss_queue *queue = &stream->incoming;
    if (!queue->count) return H9_KISS_IDLE;
    const struct h9_kiss_frame *frame = head(queue);
    enum h9_kiss_sink_result result = sink(context, frame->command, frame->payload, frame->length);
    if (result == H9_KISS_BUSY) return H9_KISS_BLOCKED;
    if (result == H9_KISS_DROP) ++stream->rejected;
    advance(queue);
    return H9_KISS_PROGRESS;
}

int h9_kiss_stream_send(struct h9_kiss_stream *stream, uint8_t command, const uint8_t *data,
                        unsigned length)
{
    if (!data || !length || length > input_limit(command)) return 0;
    if (command == H9_KISS_DATA) {
        if (!has_ax25_address_chain(data, length)) return 0;
    } else if (command != H9_KISS_SET_HARDWARE && command != H9_KISS_CONTROL) {
        return 0;
    }
    struct h9_kiss_queue *queue = &stream->outgoing;
    if (queue->count == H9_KISS_SLOTS) {
        ++stream->outgoing_full;
        return 0;
    }
    struct h9_kiss_frame *frame = tail(queue);
    frame->command = command;
    frame->length = (uint16_t)length;
    for (unsigned i = 0; i < length; ++i) frame->payload[i] = data[i];
    ++queue->count;
    return 1;
}

static unsigned encode_chunk(const struct h9_kiss_frame *frame, uint8_t *chunk, unsigned capacity,
                             unsigned *position, unsigned *escaped)
{
    unsigned end = frame->length + 2u, used = 0;
    while (used < capacity && *position <= end) {
        if (*position == 0 || *position == end) {
            chunk[used++] = FEND;
        } else if (*position == 1) {
            chunk[used++] = frame->command;
        } else {
            uint8_t byte = frame->payload[*position - 2u];
            if (needs_escape(byte) && !*escaped) {
                chunk[used++] = FESC;
                *escaped = 1;
                continue;
            }
            chunk[used++] = *escaped ? (byte == FEND ? TFEND : TFESC) : byte;
            *escaped = 0;
        }
        ++*position;
    }
    return used;
}

enum h9_kiss_work_result h9_kiss_stream_notify(struct h9_kiss_stream *stream, unsigned max_payload,
                                              void *context, h9_kiss_notifier notify)
{
    struct h9_kiss_queue *queue = &stream->outgoing;
    if (!queue->count) return H9_KISS_IDLE;
    uint8_t chunk[H9_KISS_NOTIFY_MAX];
    if (!max_payload) max_payload = H9_KISS_NOTIFY_DEFAULT;
    if (max_payload > sizeof chunk) max_payload = sizeof chunk;
    const struct h9_kiss_frame *frame = head(queue);
    unsigned position = stream->send_position, escaped = stream->send_escaped;
    unsigned size = encode_chunk(frame, chunk, max_payload, &position, &escaped);
    if (!notify(context, chunk, size)) {
        ++stream->notify_failures;
        if (stream->notify_streak != UINT32_MAX) ++stream->notify_streak;
        return H9_KISS_BLOCKED;
    }
    stream->notify_streak = 0;
    stream->notified_bytes += size;
    if (position > frame->length + 2u) {
        stream->send_position = stream->send_escaped = 0;
        advance(queue);
    } else {
        stream->send_position = (uint16_t)position;
        stream->send_escaped = (uint8_t)escaped;
    }
    return H9_KISS_PROGRESS;
}
