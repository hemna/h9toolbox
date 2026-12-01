#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define APRS_HOST_TEST
static uint32_t ticks, working_tx = 14628000;
static uint8_t bytes[0x12bbc];
static unsigned setting = 3, logical, routed;
static uint32_t frequencies[4] = {14628000, 14628000, 43550000, 43050000};
static uint32_t vfo_offset;
static uint8_t vfo_direction;
static const char *long_name;

static uint32_t stock_word(unsigned address)
{
    if (address == 0xc120) return 13600000;
    if (address == 0xc124) return 17400000;
    return frequencies[(address - 0x11ca0) / 4];
}

#define TICK ticks
#define APRS_STOCK_BYTE(address) bytes[address]
#define APRS_STOCK_WORD(address) stock_word(address)
#define APRS_WORKING_TX() working_tx
#define APRS_NOR_READY 1
#define APRS_DECODE_VFO(data) (*(const uint32_t *)(data))
#include "aprs_send.c"

struct aprs aprs_host = { .mycall = "N0CALL" };
unsigned aprs_tx_setting(void) { return setting; }
unsigned aprs_logical_side(void) { return logical; }
int aprs_route_on_side(unsigned side) { return logical == side && routed == side; }
void aprs_side(unsigned side) { logical = routed = side; working_tx = frequencies[side * 2 + 1]; }

unsigned put_str(char *out, const char *text)
{
    strcpy(out, text);
    return (unsigned)strlen(text);
}

unsigned put_uint(char *out, unsigned value) { return (unsigned)sprintf(out, "%u", value); }

int radio_partition_read(unsigned partition, unsigned offset, void *dst, unsigned length)
{
    assert(partition == 4);
    if (offset == 0xd40 + 8 * 6 && length == 8) memcpy(dst, "LOCAL   ", length);
    else if (offset == 0x196e && length == 1) memcpy(dst, &vfo_direction, length);
    else if (offset == 0xcb4 && length == 4) memcpy(dst, &vfo_offset, length);
    else return 1;
    return 0;
}

void channel_label_display_name(const struct channel_labels_io *io, unsigned channel, char *label)
{
    (void)io;
    assert(channel == 7);
    strcpy(label, long_name ? long_name : "");
}

int main(void)
{
    struct tx_display display = {0};
    bytes[0x11aea] = bytes[0x12bb3] = 1;
    bytes[0x11af0] = 7;
    preview_tx(&display);
    assert(!strcmp(display.text, "TX LOCAL - 430.5000 MHz") && logical == 0 && routed == 0);
    assert(tx_scroll_offset(display.length, 1000) == 0);

    bytes[0x12bba] = 1;
    assert(preview_frequency(1) == 43550000);
    bytes[0x11aed] = 1;
    assert(preview_frequency(1) == 43050000);
    bytes[0x12bba] = bytes[0x11aed] = 0;

    long_name = "Neighborhood Packet Channel 1234";
    preview_tx(&display);
    assert(!strcmp(display.text, "TX Neighborhood Packet Channel 1234 - 430.5000 MHz"));
    unsigned last = display.length - TX_CELLS;
    unsigned end = 100 + 23 * (last - 1);
    assert(tx_scroll_offset(display.length, 99) == 0);
    assert(tx_scroll_offset(display.length, 100) == 1);
    assert(tx_scroll_offset(display.length, 123) == 2);
    assert(tx_scroll_offset(display.length, end) == last);
    assert(tx_scroll_offset(display.length, end + 99) == last);
    assert(tx_scroll_offset(display.length, end + 100) == 0);

    struct send_route route;
    prepare_route(&route);
    assert(route.frequency == 43050000 && route_matches(&route));
    char info[APRS_TX_INFO_MAX + 1];
    uint8_t kiss[APRS_TX_KISS_MAX];
    unsigned length = 0;
    assert(!problem(I_STATUS, info, kiss, &length, 0, 0, &route) && length);
    routed = 0;
    assert(!route_matches(&route));

    logical = 0;
    bytes[0x11aea] = 0;
    frequencies[2] = frequencies[3] = 14550000;
    vfo_direction = 1;
    vfo_offset = 60000;
    preview_tx(&display);
    assert(!strcmp(display.text, "TX VFO B - 144.9000 MHz"));
    puts("APRS Send route labels, scrolling, VFO offsets and non-2m send validation passed.");
    return 0;
}
