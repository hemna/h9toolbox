#ifndef H9_BLE_CONTROL_PROTOCOL_H
#define H9_BLE_CONTROL_PROTOCOL_H

#include <stdint.h>

enum {
    H9_CONTROL_GET = 1,
    H9_CONTROL_SET = 2,
    H9_CONTROL_GET_REPLY = 0x81,  /* the type, then the 18-byte record */
    H9_CONTROL_SET_REPLY = 0x82,  /* the type, then the result code */
    H9_CONTROL_GET_BYTES = 2,     /* op, side */
    H9_CONTROL_SIDE = 0xff,       /* the side the radio has selected */
    H9_CONTROL_FIELDS = 18,       /* side, then rx 4, tx 4, tones 4, dir, offset 4 */
    H9_CONTROL_SET_BYTES = 1 + H9_CONTROL_FIELDS,
    H9_CONTROL_GET_REPLY_BYTES = 1 + H9_CONTROL_FIELDS,
    H9_CONTROL_SET_REPLY_BYTES = 2,
};

/* SET reply result codes. */
enum {
    H9_CONTROL_APPLIED = 0x00,
    H9_CONTROL_BAD_SIDE = 0x81,
    H9_CONTROL_BAD_FREQUENCY = 0x82,
    H9_CONTROL_BAD_TONE = 0x83,
    H9_CONTROL_BAD_DIRECTION = 0x84,
    H9_CONTROL_LOCKED = 0x85,
    H9_CONTROL_WRITE_FAILED = 0x86,
    H9_CONTROL_TRACKING = 0x87,
    H9_CONTROL_TX_ACTIVE = 0x88,
};

/* One VFO as the radio stores it. Frequencies and the offset are 10 Hz units;
 * tones keep the radio's two-byte code with 0xffff for none. */
struct h9_control_vfo {
    uint8_t side, direction;
    uint32_t rx, tx, offset;
    uint16_t rx_tone, tx_tone;
};

struct h9_control_io {
    void *context;
    /* Queue one control reply. Return zero when the outgoing queue is full. */
    int (*reply)(void *, const uint8_t *, unsigned);
    /* Fill the side's stored settings. side may be H9_CONTROL_SIDE; the call
     * stores the resolved side. Return zero only when the record is
     * unreadable; an empty record reads as frequency zero. */
    int (*read)(void *, struct h9_control_vfo *);
    /* Write the record and refresh the radio, or refuse with a result code.
     * This holds the PIN gate: it is the only thing a SET can reach. */
    uint8_t (*apply)(void *, struct h9_control_vfo *);
};

enum h9_control_result { H9_CONTROL_UNHANDLED, H9_CONTROL_HANDLED, H9_CONTROL_BUSY };

/* data is the frame payload: the operation byte, then its fields. */
enum h9_control_result h9_control_command(const struct h9_control_io *,
                                          const uint8_t *, unsigned);

/* The radio's four-byte frequency fields and the wire share one layout:
 * little-endian BCD in 10 Hz units. read returns zero on a byte that is not
 * BCD and leaves the value alone. */
int h9_control_f10_read(const uint8_t *, uint32_t *);
void h9_control_f10_write(uint32_t, uint8_t *);

#endif
