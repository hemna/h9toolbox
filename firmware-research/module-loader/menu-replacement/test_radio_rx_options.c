#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint32_t option_cache, stock_vm;
static uint8_t aprs_enabled, aprs_side;
static uint32_t current_freq, a_freq, b_freq;
static uint16_t stock_43, stock_4e, live_43, live_4e;
static unsigned rf_busy, rf_writes;
static int vm_length = -252;
static int skip_write;
static unsigned write_calls;
static uint8_t stock_speed;
static int speed_length = -252;
static uint32_t speed_record;

static uint8_t pf_memory[0x11b00];
static unsigned enqueued;
#define PF_BYTE(address) pf_memory[address]
#define PF_ENQUEUE(event) (enqueued = (event))

#define H9_KISS_REPLY
struct h9_reply_window;
static struct h9_reply_window window;
static uint32_t clock_tick;
static unsigned route, scan, home = 3, screen;
static unsigned live_mode, live_af;
static unsigned read_rf(unsigned reg);
#define H9_REPLY (&window)
#define REPLY_TICK clock_tick
#define REPLY_ROUTE route
#define REPLY_HOME home
#define REPLY_SCREEN screen
#define REPLY_SCAN scan
#define REPLY_READ(reg) read_rf(reg)
#define RADIO_RX_STATE option_cache
#define APRS_ENABLED aprs_enabled
#define APRS_SIDE aprs_side
#define CURRENT_FREQ current_freq
#define VFO_A_FREQ a_freq
#define VFO_B_FREQ b_freq
#define STOCK_43 stock_43
#define STOCK_4E stock_4e
#define RF_BUSY rf_busy
#define RX_OPTIONS option_cache
#include "radio_rx_options.c"
#include "radio_storage.c"

int radio_vm_read(unsigned key, void *dst, unsigned length)
{
    if (key == GNSS_SPEED_VM_KEY) {
        if (speed_length == sizeof speed_record) memcpy(dst, &speed_record, length);
        return speed_length;
    }
    assert(key == RADIO_RX_OPTIONS_VM_KEY && length == sizeof stock_vm);
    if (vm_length == sizeof stock_vm) memcpy(dst, &stock_vm, length);
    return vm_length;
}

int h9_rx_vm_read(unsigned key, void *dst, unsigned length)
{ return radio_vm_read(key, dst, length); }

static unsigned read_rf(unsigned reg)
{
    assert(reg == RF_MODE || reg == RF_AF);
    return reg == RF_MODE ? live_mode : live_af;
}

void h9_rx_write(unsigned reg, unsigned value)
{
    ++rf_writes;
    if (reg == 0x43) live_43 = value;
    else if (reg == 0x4e) live_4e = value;
    else if (reg == RF_MODE) live_mode = value;
    else if (reg == RF_AF) live_af = value;
    else assert(0);
}

int radio_vm_write(unsigned key, const void *src, unsigned length)
{
    if (key == GNSS_SPEED_VM_KEY) {
        if (!skip_write) memcpy(&speed_record, src, length);
        speed_length = length;
        return length;
    }
    assert(key == RADIO_RX_OPTIONS_VM_KEY && length == sizeof stock_vm);
    ++write_calls;
    if (!skip_write) memcpy(&stock_vm, src, length);
    vm_length = length;
    return length;
}

int radio_partition_read(unsigned p, unsigned offset, void *dst, unsigned length)
{ assert(p == 4 && offset == GNSS_SPEED_OFFSET && length == 1); *(uint8_t *)dst = stock_speed; return 0; }
int radio_partition_write(unsigned p, unsigned offset, const void *src, unsigned length)
{
    assert(p == 4 && offset == GNSS_SPEED_OFFSET && length == 1);
    stock_speed = *(const uint8_t *)src;
    assert(stock_speed <= GNSS_MS);
    return 0;
}
int radio_bt_read(unsigned offset, void *dst, unsigned length)
{ (void)offset; (void)dst; (void)length; assert(0); return RADIO_INVALID; }
int radio_bt_write(unsigned offset, const void *src, unsigned length)
{ (void)offset; (void)src; (void)length; assert(0); return RADIO_INVALID; }

static unsigned get(unsigned setting)
{
    uint8_t value = 0xff;
    assert(radio_stock_storage.read(setting, &value, 1) == RADIO_OK);
    return value;
}

static int set(unsigned setting, uint8_t value)
{ return radio_stock_storage.write(setting, &value, 1); }

static void test_gnss_speed(void)
{
    stock_speed = GNSS_KNOTS;
    assert(get(GNSS_SPEED_OFFSET) == GNSS_KNOTS);
    assert(set(GNSS_SPEED_OFFSET, GNSS_MPH) == RADIO_OK && stock_speed == GNSS_KNOTS);
    assert(get(GNSS_SPEED_OFFSET) == GNSS_MPH);
    skip_write = 1;
    assert(set(GNSS_SPEED_OFFSET, GNSS_MS) == RADIO_IO_ERROR && get(GNSS_SPEED_OFFSET) == GNSS_MPH);
    skip_write = 0;
    assert(set(GNSS_SPEED_OFFSET, GNSS_MS) == RADIO_OK && get(GNSS_SPEED_OFFSET) == GNSS_MS);
    speed_record = 0x12345678;
    assert(set(GNSS_SPEED_OFFSET, GNSS_MPH) == RADIO_IO_ERROR && speed_record == 0x12345678);
    assert(set(GNSS_SPEED_OFFSET, GNSS_KMH) == RADIO_OK && speed_record == 0x12345678);
    stock_speed = 3;
    assert(get(GNSS_SPEED_OFFSET) == 0xff);
    assert(set(GNSS_SPEED_OFFSET, 4) == RADIO_INVALID);
}

static void test_vm(void)
{
    h9_rx_restore();
    assert(option_cache == RADIO_RX_OPTIONS_MAGIC);
    assert(get(RADIO_RX_SCAN_SETTING) == 0 && get(RADIO_RX_TAIL_SETTING) == 0 &&
           get(RADIO_RX_FILTER_SETTING) == 0);
    assert(set(RADIO_RX_SCAN_SETTING, 2) == RADIO_OK);
    assert(set(RADIO_RX_TAIL_SETTING, 4) == RADIO_OK);
    assert(set(RADIO_RX_FILTER_SETTING, 2) == RADIO_OK);
    assert(set(RADIO_RX_FILTER_SETTING, 2) == RADIO_OK);
    assert(set(RADIO_RX_FILTER_SETTING, 3) == RADIO_INVALID);
    assert(set(RADIO_RX_TAIL_SETTING, 5) == RADIO_INVALID);
    assert(set(RADIO_RX_SCAN_SETTING, 3) == RADIO_INVALID);
    assert(write_calls == 3);
    option_cache = 0;
    live_43 = h9_rx_register(0x43, 0x405c);
    live_4e = h9_rx_register(0x4e, 0x6f15);
    assert(live_43 == 0x405c && live_4e == 0x6f15);
    h9_rx_restore();
    assert(get(RADIO_RX_SCAN_SETTING) == 2 && get(RADIO_RX_TAIL_SETTING) == 4 &&
           get(RADIO_RX_FILTER_SETTING) == 2);

    assert(live_43 == 0x485c && live_4e == 0x6915 && rf_writes == 2);
    h9_rx_restore();
    assert(rf_writes == 2);
    uint32_t wanted = option_cache;
    skip_write = 1;
    assert(set(RADIO_RX_TAIL_SETTING, 1) == RADIO_IO_ERROR);
    assert(option_cache == wanted && stock_vm == wanted);
    skip_write = 0;
    stock_vm = 0x12345678;
    assert(set(RADIO_RX_SCAN_SETTING, 1) == RADIO_IO_ERROR);
    assert(write_calls == 4 && stock_vm == 0x12345678);
    option_cache = 0;
    h9_rx_restore();
    assert(option_cache == RADIO_RX_OPTIONS_MAGIC);
}

static void test_rf(void)
{
    const unsigned squelch = 0x6f15, filter = 0x405c;
    static const unsigned delay[] = { 3, 2, 1, 0, 0 };
    for (unsigned tail = 0; tail < sizeof delay / sizeof *delay; ++tail) {
        option_cache = RADIO_RX_OPTIONS_MAGIC | (tail << RADIO_RX_TAIL_SHIFT);
        assert(h9_rx_register(0x4e, squelch) == ((squelch & ~0x600u) | (delay[tail] << 9)));
        assert(h9_rx_register(0x4e, squelch & ~0x600u) == (squelch & ~0x600u));
        assert(h9_rx_close_immediately() == (tail == 4));
    }
    option_cache |= 1 << RADIO_RX_FILTER_SHIFT;
    assert(h9_rx_register(0x43, filter) == 0x445c);
    assert(h9_rx_register(0x43, 0x485c) == 0x485c);
    assert(h9_rx_register(0x43, 0x105c) == 0x125c);
    assert(h9_rx_register(0x42, filter) == filter);
    option_cache ^= 3 << RADIO_RX_FILTER_SHIFT;
    assert(h9_rx_register(0x43, filter) == 0x485c);
    assert(h9_rx_register(0x43, 0x4a5c) == 0x4a5c);

    aprs_enabled = 1;
    aprs_side = 0;
    a_freq = 14439000;
    b_freq = 14500000;
    current_freq = a_freq;
    assert(h9_rx_close_immediately());
    aprs_side = 1;
    assert(!h9_rx_close_immediately());
    assert(h9_rx_register(0x4e, squelch) == squelch);
    current_freq = b_freq;
    assert(h9_rx_close_immediately());
    aprs_side = 2;
    assert(!h9_rx_close_immediately());
    assert(h9_rx_register(0x4e, squelch) == squelch);
    assert(h9_rx_register(0x43, filter) == 0x485c);

    stock_vm = option_cache;
    rf_busy = 1;
    assert(set(RADIO_RX_FILTER_SETTING, 0) == RADIO_OK);
    h9_rx_restore();
    assert(live_43 == 0x485c && live_4e == 0x6915 && rf_writes == 2);
    rf_busy = 0;
    h9_rx_restore();
    assert(live_43 == filter && live_4e == squelch && rf_writes == 4);
    current_freq = a_freq;
    h9_rx_restore();
    assert(live_4e == 0x6915 && rf_writes == 5);
    assert(set(RADIO_RX_TAIL_SETTING, 0) == RADIO_OK);
    h9_rx_restore();
    assert(live_4e == squelch && rf_writes == 6);
}

static void send_kiss(unsigned connection)
{
    window.pending = 1;
    h9_reply_poll(connection);
}

static void test_reply_window(void)
{
    aprs_enabled = 1;
    aprs_side = 2;
    route = 1;
    current_freq = b_freq = 14577000;
    live_mode = RX_SETUP;
    live_af = AF_MUTE;
    clock_tick = UINT32_MAX - 30;
    send_kiss(4);
    assert(h9_reply_listening() && live_mode == RX_OPEN && live_af == AF_FM);
    /* Stock closes squelch during the window. Preserve the latest requests. */
    live_mode = h9_rx_register(RF_MODE, RX_CLOSED);
    live_af = h9_rx_register(RF_AF, AF_MUTE);
    assert(live_mode == RX_OPEN && live_af == AF_FM);
    clock_tick += 199;
    h9_reply_poll(4);
    assert(h9_reply_listening());
    ++clock_tick;
    assert(!h9_reply_listening());
    h9_reply_poll(4);
    assert(live_mode == RX_CLOSED && live_af == AF_MUTE);

    /* A real carrier takes ownership of both paths before expiry. */
    send_kiss(4);
    live_mode = h9_rx_register(RF_MODE, RX_OPEN);
    live_af = h9_rx_register(RF_AF, AF_FM);
    clock_tick += 200;
    h9_reply_poll(4);
    assert(!window.side && live_mode == RX_OPEN && live_af == AF_FM);

    /* Stock can finish unkeying on a later tick. A stuck TX must expire. */
    live_mode = 0x4000;
    rf_busy = 1;
    send_kiss(4);
    assert(!window.side);
    clock_tick += 2;
    h9_reply_poll(4);
    assert(!window.side && live_mode == 0x4000);
    rf_busy = 0;
    live_mode = RX_SETUP;
    h9_reply_poll(4);
    assert(h9_reply_listening());
    clock_tick += 198;
    send_kiss(4);
    clock_tick += 199;
    assert(h9_reply_listening());
    h9_reply_poll(5); /* Reconnected session, before expiry. */
    assert(!window.side && live_mode == RX_SETUP);
    rf_busy = 1;
    send_kiss(5);
    clock_tick += TURNAROUND_TICKS;
    rf_busy = 0;
    h9_reply_poll(5);
    assert(!window.side && !window.pending);

    live_af = AF_MUTE;
    send_kiss(5);
    live_mode = h9_rx_register(RF_MODE, 0); /* Stock retune/power-down wins. */
    assert(!window.side && live_mode == 0 && live_af == AF_MUTE);
    live_mode = RX_SETUP;
    send_kiss(5);
    live_af = h9_rx_register(RF_AF, 0x6340); /* Another audio mode takes over. */
    assert(!window.side && live_af == 0x6340 && live_mode == RX_SETUP);
    send_kiss(5);
    assert(!window.side && live_af == 0x6340);
    h9_reply_poll(0);
    live_af = AF_MUTE;
    send_kiss(5);
    h9_reply_poll(0); /* Menu, disconnect or programming session. */
    assert(!window.side && live_af == AF_MUTE && live_mode == RX_SETUP);

    route = 0;
    send_kiss(5);
    assert(!window.side);
    route = 1;
    aprs_side = 0;
    send_kiss(5);
    assert(!window.side);
    aprs_side = 2;
    scan = 1;
    send_kiss(5);
    assert(!window.side);
    scan = 0;
    send_kiss(5);
    b_freq = current_freq += 2500;
    h9_reply_poll(5);
    assert(!window.side && !h9_reply_listening() && live_mode == RX_SETUP);
}

static void test_pf_scan(void)
{
    pf_memory[0xc3b4] = 1;
    pf_memory[0x11ac6] = 3;
    for (unsigned event = 0; event <= 55; ++event) {
        enqueued = 0;
        pf_memory[0xc3b5] = event;
        h9_pf_start_scan();
        assert(enqueued == ((event == 44 || event == 46 || event == 48 || event == 50) ? 24 : 0));
    }
    pf_memory[0xc3b5] = 44;
    const struct { unsigned address, value; } blocked[] = {
        {0xc3b4, 0}, {0xc3b4, 10}, {0x11ab0, 2}, {0x11ac6, 0}, {0x11ac2, 1}, {0x11afb, 1},
    };
    for (unsigned i = 0; i < sizeof blocked / sizeof *blocked; ++i) {
        unsigned address = blocked[i].address;
        unsigned saved = pf_memory[address];
        pf_memory[address] = blocked[i].value;
        enqueued = 0;
        h9_pf_start_scan();
        assert(!enqueued);
        pf_memory[address] = saved;
    }
    pf_memory[0xc3b4] = 2;
    pf_memory[0xc3b6] = 1;
    h9_pf_start_scan();
    assert(enqueued == 24 && pf_memory[0xc3b5] == 44 && pf_memory[0xc3b6] == 1);
}

int main(void)
{
    test_pf_scan();
    test_gnss_speed();
    test_vm();
    test_rf();
    test_reply_window();
    puts("RX option storage, filter and squelch checks passed");
}
