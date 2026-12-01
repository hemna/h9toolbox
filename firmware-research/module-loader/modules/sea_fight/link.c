/* Shared two-radio transport for the contributed games. */
#include "link.h"
#include "../aprs/aprs_core.h"

#ifndef RG_RADIO_IO
#define RG_SIDE (*(volatile uint8_t *)0x11B50u)
#define RG_ROUTE (*(volatile uint8_t *)0x11AECu)
#define RG_SPEAKER (*(const volatile uint8_t *)0x11B4Du)
#define RG_CONFIG_CALL ((const volatile uint8_t *)0xC4A1u)
#define RG_SET_SPEAKER(value) SPEAKER_ON(value)
#define RG_REFRESH() ((void (*)(unsigned))0x01E58E3Eu)(0)
#define RG_WORKING_TX() ((uint32_t (*)(uint32_t, unsigned))0x01E56AE2u)( \
    *(const volatile uint8_t *)0x12BBAu ? *(const volatile uint32_t *)0x11C8Cu : TX_FREQ, \
    *(const volatile uint8_t *)0x12259u)
#define RG_SEND_KISS(data, length) ((void (*)(const uint8_t *, unsigned))STOCK_KISS_TX)(data, length)
#endif

#define INFO_START 17u
#define PREFIX_LENGTH 12u
#define GAME_DEST "APZH9T"

static uint8_t hex_char(unsigned value)
{
    return (uint8_t)(value < 10 ? '0' + value : 'A' + value - 10);
}

static int hex_value(uint8_t byte)
{
    if (byte >= '0' && byte <= '9') return byte - '0';
    if (byte >= 'A' && byte <= 'F') return byte - 'A' + 10;
    return -1;
}

static void pack_byte(char *out, uint8_t value)
{
    out[0] = (char)hex_char(value >> 4);
    out[1] = (char)hex_char(value & 15);
}

static int unpack_byte(const uint8_t *in)
{
    int hi = hex_value(in[0]), lo = hex_value(in[1]);
    return hi >= 0 && lo >= 0 ? hi * 16 + lo : -1;
}

static int same_station(const uint8_t *a, const uint8_t *b)
{
    for (unsigned i = 0; i < 6; ++i) if (a[i] != b[i]) return 0;
    return !((a[6] ^ b[6]) & 0x1e);
}

static void read_config_call(char *call)
{
    unsigned n = 0;
    while (n < 6 && RG_CONFIG_CALL[n] > ' ' && RG_CONFIG_CALL[n] <= '~') {
        call[n] = (char)RG_CONFIG_CALL[n];
        ++n;
    }
    unsigned ssid = RG_CONFIG_CALL[6];
    if (n && ssid && ssid <= 15) {
        call[n++] = '-';
        if (ssid >= 10) { call[n++] = '1'; ssid -= 10; }
        call[n++] = (char)('0' + ssid);
    }
    call[n] = 0;
}

static void draw_line(unsigned y, const char *text, uint16_t color)
{
    gfx_fill(0, y, H9_WIDTH, 9, UI_BG);
    gfx_text(4, y, text, 25, 1, color, UI_BG);
}

static unsigned get_key(unsigned (*key)(void))
{
    for (;;) {
        unsigned pressed = key();
        if (pressed) return pressed;
        h9_delay(10);
    }
}

int rg_open(struct rg_link *link, unsigned game, unsigned (*key)(void))
{
    uint8_t probe[APRS_TX_FRAME_MAX];
    read_config_call(link->callsign);
    unsigned rx = aprs_rx_side(), setting = aprs_tx_setting();
    if (rx > 1 || setting > 4 || !aprs_tx_frame(probe, link->callsign, GAME_DEST, 0, ">H9 game")) {
        gfx_fill(0, 0, H9_WIDTH, H9_HEIGHT, UI_BG);
        draw_line(52, "CHECK APRS CALL/RX/TX", UI_DANGER);
        draw_line(108, "BACK: EXIT", UI_DIM);
        while (get_key(key) != H9_KEY_BACK) {}
        return 0;
    }
    for (unsigned i = 0; i < sizeof link->sender; ++i) link->sender[i] = probe[7 + i];
    link->game = (uint8_t)game;
    link->role = RG_HOST;
    gfx_fill(0, 0, H9_WIDTH, H9_HEIGHT, UI_BG);
    draw_line(12, "RADIO LINK", UI_ACCENT);
    draw_line(33, "UP: HOST  DOWN: JOIN", UI_TEXT);
    draw_line(75, "DIGITS: ROOM NUMBER", UI_TEXT);
    draw_line(108, "MENU: REVIEW  BACK: EXIT", UI_DIM);
    for (;;) {
        draw_line(47, link->role == RG_HOST ? "ROLE: HOST" : "ROLE: JOIN", UI_ACCENT);
        char room[] = { 'R', 'O', 'O', 'M', ' ', (char)('0' + link->room / 10), (char)('0' + link->room % 10), 0 };
        draw_line(90, room, UI_ACCENT);
        unsigned pressed = get_key(key);
        if (pressed == H9_KEY_BACK) return 0;
        if (pressed == H9_KEY_MENU) break;
        if (pressed == H9_KEY_UP) link->role = RG_HOST;
        else if (pressed == H9_KEY_DOWN) link->role = RG_JOIN;
        else if (pressed >= 2 && pressed <= 11) link->room = (uint8_t)((link->room * 10 + pressed - 2) % 100);
    }

    link->home_side = RG_SIDE >> 7;
    link->home_route = RG_ROUTE;
    link->home_speaker = RG_SPEAKER & 1u;
    link->rx_side = (uint8_t)rx;
    link->tx_setting = (uint8_t)setting;
    link->tx_side = setting < 4 ? setting & 1u : link->home_side;
    link->active = 1;
    aprs_side(link->tx_side);
    link->frequency = aprs_route_on_side(link->tx_side) ? RG_WORKING_TX() : 0;
    aprs_side(link->rx_side);
    aprs_quiet();

    gfx_fill(0, 0, H9_WIDTH, H9_HEIGHT, UI_BG);
    char frequency[] = "---.----";
    uint32_t digits = link->frequency / 10u;
    if (digits)
        for (unsigned i = 8; i--;) {
            if (i == 3) continue;
            frequency[i] = (char)('0' + digits % 10u);
            digits /= 10u;
        }
    draw_line(25, link->callsign, UI_TEXT);
    draw_line(45, "DIRECT PACKETS TX MHZ", UI_ACCENT);
    draw_line(64, frequency, UI_ACCENT);
    draw_line(108, link->frequency ? "MENU: BEGIN  BACK: EXIT" : "TX UNAVAILABLE. BACK", UI_DIM);
    for (;;) {
        unsigned next = get_key(key);
        if (next == H9_KEY_BACK) { rg_close(link); return 0; }
        if (next == H9_KEY_MENU && link->frequency) break;
    }
    if (link->role == RG_HOST) {
        link->session = (uint16_t)(TICK ^ (TICK >> 16));
        if (!link->session) link->session = 1;
    }
    RING_READ = (uint16_t)(RING_WRITE & RING_MASK);
    return 1;
}

void rg_close(struct rg_link *link)
{
    if (!link->active) return;
    link->active = 0;
    /* Restore the last tuned side, then the logical Dual Watch selection. */
    aprs_side(link->home_route <= 1 ? link->home_route : link->home_side);
    RG_SIDE = (uint8_t)((RG_SIDE & 0x7fu) | (link->home_side << 7));
    RG_ROUTE = link->home_route;
    RG_REFRESH();
    RG_SET_SPEAKER(link->home_speaker);
}

void rg_bind(struct rg_link *link, const struct rg_packet *packet)
{
    for (unsigned i = 0; i < 7; ++i) link->partner[i] = packet->source[i];
    link->bound = 1;
    if (link->role == RG_JOIN) link->session = packet->session;
}

static int unpack_frame(struct rg_link *link, struct rg_packet *packet)
{
    const uint8_t *p = link->frame;
    unsigned n = link->used;
    if (n < INFO_START + PREFIX_LENGTH || p[0] != 0 || (p[7] & 1u) || !(p[14] & 1u) ||
        p[8] == (' ' << 1) || p[15] != 0x03 || p[16] != 0xf0)
        return 0;
    for (unsigned i = 0; i < 6; ++i) if (p[1 + i] != (GAME_DEST[i] << 1)) return 0;
    if (same_station(link->sender, p + 8)) return 0;
    if (link->bound && !same_station(link->partner, p + 8)) return 0;
    for (unsigned i = 8; i < 14; ++i) {
        int c = p[i] >> 1;
        if ((p[i] & 1u) || !((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ')) return 0;
    }
    for (unsigned i = 0; i < sizeof packet->source; ++i) packet->source[i] = p[i + 8];
    p += INFO_START;
    if (p[0] != '>' || p[1] != 'H' || p[2] != link->game || unpack_byte(p + 3) != link->room ||
        p[5] != (link->role == RG_HOST ? 'J' : 'H')) return 0;
    int hi = unpack_byte(p + 6), lo = unpack_byte(p + 8), sequence = unpack_byte(p + 10);
    if (hi < 0 || lo < 0 || sequence < 0 || !(hi | lo)) return 0;
    unsigned session = (unsigned)hi * 256 + (unsigned)lo;
    if (link->session && session != link->session) return 0;
    p += PREFIX_LENGTH;
    n -= INFO_START + PREFIX_LENGTH;
    if (!n || !(n & 1u) || n > 1 + 2 * RG_DATA_MAX) return 0;
    packet->kind = *p++;
    packet->session = (uint16_t)session;
    packet->sequence = (uint8_t)sequence;
    packet->length = (uint8_t)(n / 2u);
    for (unsigned i = 0; i < packet->length; ++i) {
        int value = unpack_byte(p + 2 * i);
        if (value < 0) return 0;
        packet->data[i] = (uint8_t)value;
    }
    return 1;
}

int rg_feed(struct rg_link *link, struct rg_packet *packet, uint8_t byte)
{
    if (byte == 0xc0) {
        int accepted = !link->drop && unpack_frame(link, packet);
        link->used = link->drop = 0;
        return accepted;
    }
    if (byte == 0xdb || link->used == sizeof link->frame) link->drop = 1;
    else if (!link->drop) link->frame[link->used++] = byte;
    return 0;
}

int rg_poll(struct rg_link *link, struct rg_packet *packet)
{
    unsigned read = RING_READ & RING_MASK, write = RING_WRITE & RING_MASK;
    while (read != write) {
        uint8_t byte = RING[read];
        read = (read + 1) & RING_MASK;
        if (rg_feed(link, packet, byte)) { RING_READ = (uint16_t)read; return 1; }
    }
    RING_READ = (uint16_t)read;
    return 0;
}

int rg_send(struct rg_link *link, unsigned kind, unsigned seq, const uint8_t *data, unsigned length)
{
    if (!link->active || !link->session || length > RG_DATA_MAX) return RG_NO_ROUTE;
    if (link->sent && (uint32_t)(TICK - link->last_tx) < 200) return RG_THROTTLED;
    char info[PREFIX_LENGTH + 2 * RG_DATA_MAX + 2] = { '>', 'H', (char)link->game };
    pack_byte(info + 3, link->room);
    info[5] = link->role == RG_HOST ? 'H' : 'J';
    pack_byte(info + 6, (uint8_t)(link->session >> 8));
    pack_byte(info + 8, (uint8_t)link->session);
    pack_byte(info + 10, (uint8_t)seq);
    info[PREFIX_LENGTH] = (char)kind;
    for (unsigned i = 0; i < length; ++i) pack_byte(info + PREFIX_LENGTH + 1 + 2 * i, data[i]);
    info[PREFIX_LENGTH + 1 + 2 * length] = 0;
    /* All frame fields are alphanumeric addresses, UI bytes and a printable
     * hexadecimal payload; none can contain a KISS delimiter or escape. */
    uint8_t kiss[APRS_TX_FRAME_MAX + 3];
    unsigned size = aprs_tx_frame(kiss + 2, link->callsign, GAME_DEST, 0, info);
    if (!size || aprs_tx_setting() != link->tx_setting) return RG_NO_ROUTE;
    kiss[0] = 0xc0;
    kiss[1] = 0;
    kiss[size + 2] = 0xc0;
    aprs_side(link->tx_side);
    int ready = aprs_route_on_side(link->tx_side) && RG_WORKING_TX() == link->frequency;
    if (ready) {
        RG_SEND_KISS(kiss, size + 3);
        link->last_tx = TICK;
        link->sent = 1;
    }
    aprs_side(link->rx_side);
    aprs_quiet();
    return ready ? RG_SENT : RG_NO_ROUTE;
}
