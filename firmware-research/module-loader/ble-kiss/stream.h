#ifndef H9_BLE_KISS_STREAM_H
#define H9_BLE_KISS_STREAM_H

#include <stdint.h>

enum {
    H9_KISS_DATA = 0,
    H9_KISS_TXDELAY = 1,
    H9_KISS_SET_HARDWARE = 6,
    H9_KISS_CONTROL = 15,         /* Toolbox Control, see control_protocol.h */
    H9_KISS_MAX_CONTROL = 19,     /* a 19-byte SET request or GET reply; a SET reply is 2 */
    H9_KISS_MIN_AX25 = 15,
    H9_KISS_MAX_AX25 = 329,       /* 256 information bytes and up to eight digipeaters */
    H9_KISS_MAX_HARDWARE = 251,
    H9_KISS_MODEM_BURST = 511,    /* leave room for the modem's idle-triggered 512-byte DMA */
    H9_KISS_SLOTS = 2,
    H9_KISS_NOTIFY_DEFAULT = 20,
    H9_KISS_NOTIFY_MAX = 182,
};

enum h9_kiss_sink_result { H9_KISS_ACCEPT, H9_KISS_BUSY, H9_KISS_DROP };
enum h9_kiss_work_result { H9_KISS_IDLE, H9_KISS_PROGRESS, H9_KISS_BLOCKED };

/* Run this callback in the native radio task. ACCEPT means the consumer owns
 * a copy or has finished using the bytes. BUSY keeps the same frame pending.
 * A denial by the radio or session policy must use DROP. */
typedef enum h9_kiss_sink_result (*h9_kiss_sink)(void *, uint8_t command,
                                                const uint8_t *, unsigned);

/* Return nonzero only after the complete chunk has been copied or enqueued. */
typedef int (*h9_kiss_notifier)(void *, const uint8_t *, unsigned);

struct h9_kiss_frame {
    uint16_t length;
    uint8_t command, payload[H9_KISS_MAX_AX25];
};

struct h9_kiss_queue {
    struct h9_kiss_frame slot[H9_KISS_SLOTS];
    uint8_t head, count;
};

struct h9_kiss_stream {
    struct h9_kiss_queue incoming, outgoing;
    uint16_t send_position;
    uint8_t receive_state, send_escaped;
    uint32_t malformed, incoming_full, outgoing_full, rejected;
    uint32_t notify_failures, notify_streak, notified_bytes;
};

/* Serialize access per connection. Callbacks must not reenter the same
 * queue or retain its buffers. A dispatch callback may enqueue a reply. */
void h9_kiss_stream_reset(struct h9_kiss_stream *);
/* Discard only the in-progress input frame after loss of stream bytes. */
void h9_kiss_stream_resync(struct h9_kiss_stream *);
/* Copy decoded input into the bounded dispatch queue. No radio I/O here. */
void h9_kiss_stream_receive(struct h9_kiss_stream *, const uint8_t *, unsigned);
enum h9_kiss_work_result h9_kiss_stream_dispatch(struct h9_kiss_stream *, void *, h9_kiss_sink);

/* Copy one outbound DATA or SetHardware frame. Return zero if unavailable. */
int h9_kiss_stream_send(struct h9_kiss_stream *, uint8_t command, const uint8_t *, unsigned);
/* Offer one ordered chunk. Use zero for the default ATT payload capacity. */
enum h9_kiss_work_result h9_kiss_stream_notify(struct h9_kiss_stream *, unsigned max_payload,
                                              void *, h9_kiss_notifier);

/* Stock modem UART envelope. Returns 0 for a malformed frame or an
 * escaped frame that exceeds one verified DMA burst. */
unsigned h9_kiss_modem_encode(const uint8_t *, unsigned, uint8_t *, unsigned);

#endif
