#include "control_protocol.h"

enum { NONE = 0xffff, MIN_F10 = 1800000u, MAX_F10 = 60000000u };

int h9_control_f10_read(const uint8_t *bytes, uint32_t *out)
{
    uint32_t value = 0, place = 1;
    for (unsigned i = 0; i < 4; ++i) {
        unsigned lo = bytes[i] & 15u, hi = bytes[i] >> 4;
        if (lo > 9 || hi > 9) return 0;
        value += (lo + 10u * hi) * place;
        place *= 100u;
    }
    *out = value;
    return 1;
}

void h9_control_f10_write(uint32_t value, uint8_t *bytes)
{
    for (unsigned i = 0; i < 4; ++i) {
        unsigned pair = value % 100u;
        bytes[i] = (uint8_t)(pair % 10u | pair / 10u << 4);
        value /= 100u;
    }
}

/* Accept the radio's own tone shapes: BCD CTCSS tenths of a hertz inside its
 * 50-300 Hz range, or a DCS code with its normal/inverted flag. Rejecting
 * individual codes the radio cannot generate would need its tone tables, about
 * 300 bytes of a fixed code window; the client's lists already carry only
 * supported ones. */
static int tone_ok(uint16_t tone)
{
    if (tone == NONE) return 1;
    /* A BCD digit above nine sets its own bit 3 plus bit 2 or 1; the octal
     * digits of a DCS code must clear bit 3, and only bit 15 may be set. */
    if (tone & 0x8000u) return !(tone & 0x3888u);
    for (unsigned i = 0; i < 4; ++i)
        if (((tone >> (4u * i)) & 15u) > 9) return 0;
    return tone >= 0x0500 && tone <= 0x3000;
}

/* Fill v from the request and return the refusal code, or zero when valid. */
static uint8_t parse(const uint8_t *data, struct h9_control_vfo *v)
{
    uint32_t rx = 0, tx = 0, offset = 0;
    int rx_bcd = h9_control_f10_read(data + 2, &rx);
    int tx_bcd = h9_control_f10_read(data + 6, &tx);
    int offset_bcd = h9_control_f10_read(data + 15, &offset);
    int simplex = data[6] == 0xff && data[7] == 0xff && data[8] == 0xff && data[9] == 0xff;
    *v = (struct h9_control_vfo){
        .side = data[1], .direction = data[14], .rx = rx, .tx = tx, .offset = offset,
        .rx_tone = (uint16_t)(data[10] | data[11] << 8),
        .tx_tone = (uint16_t)(data[12] | data[13] << 8),
    };
    /* The record has one spelling for "no tone"; a client may send zero. */
    if (!v->rx_tone) v->rx_tone = NONE;
    if (!v->tx_tone) v->tx_tone = NONE;
    if (simplex) {
        v->tx = v->rx;  /* an empty TX field means simplex whatever dir/offset say */
        v->offset = 0;
        v->direction = 0;
    }
    if (v->side != 0 && v->side != 1 && v->side != H9_CONTROL_SIDE) return H9_CONTROL_BAD_SIDE;
    if (!rx_bcd || rx < MIN_F10 || rx > MAX_F10) return H9_CONTROL_BAD_FREQUENCY;
    if (!tone_ok(v->rx_tone) || !tone_ok(v->tx_tone)) return H9_CONTROL_BAD_TONE;
    if (simplex) return 0;
    if (!tx_bcd || tx < MIN_F10 || tx > MAX_F10) return H9_CONTROL_BAD_FREQUENCY;
    if (v->direction > 2 || !offset_bcd) return H9_CONTROL_BAD_DIRECTION;
    if (v->direction == 0) return offset || tx != rx ? H9_CONTROL_BAD_DIRECTION : 0;
    if (!offset) return H9_CONTROL_BAD_DIRECTION;
    /* The radio transmits the stored TX word, not RX shifted by the offset, so
     * both must describe the same repeater. */
    if (v->direction == 1 ? (offset > rx || rx - offset != tx) : rx + offset != tx)
        return H9_CONTROL_BAD_DIRECTION;
    return 0;
}

/* code is negative for a GET, which returns the record; a SET returns only its
 * code. Never echo a refused request back as if the radio had stored it. */
static int send(const struct h9_control_io *io, int code, const struct h9_control_vfo *v)
{
    uint8_t out[H9_CONTROL_GET_REPLY_BYTES];
    unsigned n = 2;
    if (code < 0) {
        out[0] = H9_CONTROL_GET_REPLY;
        out[1] = v->side;
        h9_control_f10_write(v->rx, out + n); n += 4;
        h9_control_f10_write(v->tx, out + n); n += 4;
        out[n++] = (uint8_t)v->rx_tone; out[n++] = (uint8_t)(v->rx_tone >> 8);
        out[n++] = (uint8_t)v->tx_tone; out[n++] = (uint8_t)(v->tx_tone >> 8);
        out[n++] = v->direction;
        h9_control_f10_write(v->offset, out + n); n += 4;
    } else {
        out[0] = H9_CONTROL_SET_REPLY;
        out[1] = (uint8_t)code;
    }
    return io->reply ? io->reply(io->context, out, n) : 0;
}

enum h9_control_result h9_control_command(const struct h9_control_io *io,
                                          const uint8_t *data, unsigned length)
{
    if (!io || !data || !length) return H9_CONTROL_UNHANDLED;
    if (data[0] == H9_CONTROL_GET && length == H9_CONTROL_GET_BYTES) {
        uint8_t side = data[1];
        if (side != 0 && side != 1 && side != H9_CONTROL_SIDE) return H9_CONTROL_UNHANDLED;
        struct h9_control_vfo v;
        v.side = side;
        if (!io->read || !io->read(io->context, &v)) return H9_CONTROL_HANDLED;
        return send(io, -1, &v) ? H9_CONTROL_HANDLED : H9_CONTROL_BUSY;
    }
    if (data[0] != H9_CONTROL_SET || length != H9_CONTROL_SET_BYTES) return H9_CONTROL_UNHANDLED;
    struct h9_control_vfo v;
    uint8_t code = parse(data, &v);
    if (!code) code = io->apply ? io->apply(io->context, &v) : H9_CONTROL_WRITE_FAILED;
    return send(io, code, &v) ? H9_CONTROL_HANDLED : H9_CONTROL_BUSY;
}
