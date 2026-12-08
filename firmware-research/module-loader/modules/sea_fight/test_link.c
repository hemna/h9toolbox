/* Host-only transport tests. Nothing is sent over the air. */
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include "link.h"
#include "h9mod.h"

static uint32_t tick = 1000, frequencies[2] = { 14439000, 14501000 }, transmitted;
static uint8_t side = 0x82, route = 0, speaker = 1, setting, receptions;
static uint8_t callsign[7] = { 'N', '7', 'S', 'E', 'A', 0, 3 };
static uint8_t outbound[APRS_TX_FRAME_MAX + 3], ring[2048];
static uint16_t ring_read, ring_write;
static unsigned frame_size, refreshes, key_count;
static const unsigned keys[] = { H9_KEY_DOWN, H9_KEY_1, 8, H9_KEY_MENU, H9_KEY_MENU };
static unsigned key(void) { return keys[key_count++]; }
static void send_kiss(const uint8_t *data, unsigned length)
{
    memcpy(outbound, data, length);
    frame_size = length;
    ++transmitted;
}
#define RG_RADIO_IO
#define RG_SIDE side
#define RG_ROUTE route
#define RG_SPEAKER speaker
#define RG_CONFIG_CALL callsign
#define RG_SET_SPEAKER(value) (speaker = (value))
#define RG_REFRESH() (++refreshes)
#define RG_WORKING_TX() (frequencies[route])
#define RG_SEND_KISS(data, length) send_kiss(data, length)
#define RING ring
#define RING_WRITE ring_write
#define RING_READ ring_read
#define TICK tick
#include "link.c"
#include "../aprs/aprs_tx.c"

void h9_delay(unsigned delay) { tick += delay / 10; }
unsigned aprs_rx_side(void) { return 1; }
unsigned aprs_tx_setting(void) { return setting; }
void aprs_side(unsigned desired) { side = (uint8_t)((side & 0x7f) | desired << 7); route = (uint8_t)desired; }
void aprs_quiet(void) { speaker = 0; }
int aprs_route_on_side(unsigned desired) { return route == desired && (side >> 7) == desired; }
void gfx_fill(unsigned x, unsigned y, unsigned w, unsigned h, uint16_t color)
{
    (void)x; (void)y; (void)w; (void)h; (void)color;
}
unsigned gfx_text(unsigned x, unsigned y, const char *value, unsigned max,
                  unsigned scale, uint16_t fg, uint16_t bg)
{
    (void)y; (void)max; (void)scale; (void)fg; (void)bg;
    if (strcmp(value, "144.3900") == 0) ++receptions;
    return x;
}

static int feed(struct rg_link *link, struct rg_packet *packet, const uint8_t *data, unsigned length)
{
    unsigned count = 0;
    for (unsigned i = 0; i < length; ++i) count += rg_feed(link, packet, data[i]) != 0;
    return (int)count;
}

int main(void)
{
    struct rg_link link = {0};
    assert(rg_open(&link, 'S', key));
    assert(link.room == 16 && link.role == RG_JOIN && link.session == 0);
    assert(strcmp(link.callsign, "N7SEA-3") == 0);
    assert(route == 1 && !speaker && receptions == 1 && transmitted == 0);

    struct rg_link host = { .room = 16, .game = 'S', .role = RG_HOST, .session = 100,
                            .active = 1, .rx_side = 1, .frequency = 14439000 };
    strcpy(host.callsign, "N7SEA-4");
    uint8_t shot[] = { 6, 9 }, encoded[sizeof outbound];
    assert(rg_send(&host, 'F', 0, shot, sizeof shot) == RG_SENT);
    unsigned encoded_length = frame_size;
    memcpy(encoded, outbound, encoded_length);
    struct rg_packet packet;
    assert(feed(&link, &packet, encoded, encoded_length) == 1);
    assert(packet.kind == 'F' && packet.session == 100 && packet.sequence == 0 && packet.length == sizeof shot);
    assert(memcmp(packet.data, shot, sizeof shot) == 0);
    rg_bind(&link, &packet);
    assert(link.bound && link.session == 100);

    uint8_t response[] = { 6, 9, 1 };
    assert(rg_send(&link, 'R', 0, response, sizeof response) == RG_SENT);
    assert(feed(&link, &packet, outbound, frame_size) == 0);
    assert(feed(&host, &packet, outbound, frame_size) == 1);
    assert(packet.kind == 'R' && packet.length == sizeof response);
    assert(memcmp(packet.data, response, sizeof response) == 0);
    assert(rg_send(&link, 'R', 0, response, sizeof response) == RG_THROTTLED);
    assert(transmitted == 2);
    tick += 200;
    frequencies[0] += 100;
    assert(rg_send(&link, 'R', 0, response, sizeof response) == RG_NO_ROUTE);
    assert(transmitted == 2 && route == link.rx_side);
    frequencies[0] -= 100;
    setting = 1;
    assert(rg_send(&link, 'R', 0, response, sizeof response) == RG_NO_ROUTE);
    assert(transmitted == 2);
    setting = 0;

    /* With a bound peer, reject altered station, session, room and malformed frames. */
    encoded[9] ^= 2;
    assert(feed(&link, &packet, encoded, encoded_length) == 0);
    encoded[9] ^= 2;
    encoded[26] = 'X';
    assert(feed(&link, &packet, encoded, encoded_length) == 0);
    encoded[26] = '0';
    encoded[22] = 'F';
    assert(feed(&link, &packet, encoded, encoded_length) == 0);
    encoded[22] = '1';
    encoded[23] = 0xdb;
    assert(feed(&link, &packet, encoded, encoded_length) == 0);
    for (unsigned i = 0; i < 400; ++i) rg_feed(&link, &packet, 1);
    assert(rg_feed(&link, &packet, 0xc0) == 0);

    rg_close(&link);
    assert(side == 0x82 && route == 0 && speaker == 1 && refreshes == 1);
    assert(rg_send(&link, 'R', 0, response, sizeof response) == RG_NO_ROUTE);
}
