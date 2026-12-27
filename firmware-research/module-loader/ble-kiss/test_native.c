#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "../resident-service/runtime.h"

/* Simulate the fixed stock RAM and inject original C callbacks at the
 * board boundary. Real ATT and RF timing are covered by the radio bench. */
static union {
    uint32_t alignment;
    uint8_t bytes[0x2c000];
} ram;
static struct control control;
static struct h9_runtime_prefix runtime_prefix;
static unsigned depth;
static struct h9_reply_window test_reply;
#define H9_REPLY (&test_reply)
#define H9_BLE_HOST
#define CONTROL (&control)
#define B(addr) (ram.bytes[(addr)])
#define H(addr) (*(uint16_t *)(void *)&ram.bytes[(addr)])
#define W(addr) (*(uint32_t *)(void *)&ram.bytes[(addr)])
#define RUNTIME_PREFIX (&runtime_prefix)
#define LOCK() do { assert(!depth); depth = 1; } while (0)
#define UNLOCK() do { assert(depth); depth = 0; } while (0)
#include "native.c"

static unsigned reply_starts;
void reply_poll(unsigned connection)
{
    if (connection && test_reply.pending) ++reply_starts;
    test_reply.pending = 0;
}

static struct pin_record vm;
static int vm_good, vm_missing = 1, allow_notify = 1, usb_plugged, unplug_prekey, uart_started;
static unsigned current_cccd, connects, ads, closes, presses, releases, sent;
static unsigned usb_write_limit, usb_length, prekey, airtime;
static uint8_t partition[0x10000];   /* partition 4: VFO records, modes and shifts */
static unsigned refreshes, redraws, writes;
static int fail_writes;
static uint8_t rx_wire[1024];
static unsigned rx_length;
static uint8_t modem_wire[511], usb_wire[1024];
static unsigned modem_length;
static const uint8_t packet_body[] = {0x82, 0xa0, 0xa4, 0xa6, 0xa6, 0x40, 0x60,
    0x9c, 0x60, 0x86, 0x82, 0x98, 0x98, 0x61, 0x03, 0xf0};

void *h9_ble_alloc(unsigned count) { assert(!depth); return malloc(count); }
void h9_ble_free(void *p) { assert(!depth); free(p); }
int h9_ble_vm_read(unsigned key, void *data, unsigned count)
{
    assert(key == PIN_VM_KEY && count == sizeof vm && !depth);
    /* The stock VM answers -252 for a missing record and a negative error for
     * an unreadable partition. */
    if (!vm_good) return vm_missing ? -252 : -1;
    memcpy(data, &vm, count);
    return (int)count;
}
int h9_ble_vm_write(unsigned key, const void *data, unsigned count)
{
    assert(key == PIN_VM_KEY && count == sizeof vm && !depth);
    memcpy(&vm, data, count);
    vm_good = 1;
    return (int)count;
}
void h9_ble_set_link_parameters(unsigned handle) { assert(handle == BLE_HANDLE); ++connects; }
void h9_ble_set_state(unsigned state) { BLE_STATE = state; }
void h9_ble_advertise(unsigned enable) { assert(enable && !BLE_HANDLE); BLE_STATE = 32; ++ads; }
unsigned h9_ble_disconnect(void) { BLE_STATE = 4; ++closes; return 0; }
unsigned h9_ble_cccd(unsigned handle) { assert(handle == KISS_CCCD_HANDLE); return current_cccd; }
int h9_ble_send(unsigned handle, const uint8_t *data, unsigned length)
{
    assert(handle == KISS_NOTIFY_HANDLE && length <= 20 && !depth);
    if (!allow_notify) return -1;
    assert(rx_length + length <= sizeof rx_wire);
    memcpy(rx_wire + rx_length, data, length);
    rx_length += length;
    return 0;
}
int h9_ble_decode_ax25(const uint8_t *raw, unsigned size, void *decoded)
{ return raw != NULL && size != 0 && decoded != NULL; }
void h9_ble_write_modem(const uint8_t *wire, unsigned size)
{
    assert(wire && size >= 9 && size <= sizeof modem_wire && TX_FLAG && !depth);
    uart_started = 1;
    memcpy(modem_wire, wire, size);
    modem_length = size;
    ++sent;
}
void h9_ble_ptt_press(void)
{
    assert(!TX_FLAG && B(0x11B1Du) == SIDE >> 7 && !depth);
    TX_FLAG = 1;
    uart_started = 0;
    ++presses;
}
void h9_ble_ptt_release(unsigned arg)
{
    assert(!arg && TX_FLAG && !depth);
    TX_FLAG = 0;
    ++releases;
}
unsigned h9_ble_rf_read(unsigned reg) { return reg == 0x30 && TX_FLAG ? 0x4000 : 0; }
void h9_ble_rf_setup(unsigned redraw) { assert(!redraw); ++refreshes; }
int h9_ble_partition_read(unsigned part, unsigned at, void *dst, unsigned length)
{
    assert(part == 4 && at + length <= sizeof partition && !depth);
    memcpy(dst, partition + at, length);
    return 0;
}
int h9_ble_partition_write(unsigned part, unsigned at, const void *src, unsigned length)
{
    assert(part == 4 && at + length <= sizeof partition && !depth);
    if (fail_writes) return 1;
    ++writes;
    memcpy(partition + at, src, length);
    return 0;
}
void h9_ble_redraw(unsigned arg) { assert(!arg && !depth); ++redraws; }
void h9_ble_rf_receive(void) {}
void h9_ble_delay(unsigned delay)
{
    if (!TX_FLAG) return;
    if (uart_started) airtime = delay;
    else {
        prekey = delay;
        if (unplug_prekey) usb_plugged = 0;
    }
}
unsigned h9_usb_kiss_available(void) { return usb_plugged; }
unsigned h9_usb_kiss_write(const uint8_t *data, unsigned length)
{
    assert(!depth && usb_plugged && length <= H9_KISS_NOTIFY_DEFAULT);
    unsigned wrote = length < usb_write_limit ? length : usb_write_limit;
    assert(usb_length + wrote <= sizeof usb_wire);
    memcpy(usb_wire + usb_length, data, wrote);
    usb_length += wrote;
    return wrote;
}

static unsigned guarded(const void *data, unsigned length, void (*call)(const void *, unsigned))
{ call(data, length); return 1; }

static void advance(unsigned count)
{
    while (count--) { ++TICK; h9_ble_tick(); }
}

static void command(const char *data, unsigned length)
{
    const uint8_t start[] = {0xc0, H9_KISS_SET_HARDWARE}, end = 0xc0;
    h9_ble_att_write(start, sizeof start);
    h9_ble_att_write((const uint8_t *)data, length);
    h9_ble_att_write(&end, 1);
}

static unsigned encode_kiss(uint8_t *wire, uint8_t command, const uint8_t *body, unsigned length)
{
    unsigned size = 0;
    wire[size++] = 0xc0;
    wire[size++] = command;
    for (unsigned i = 0; i < length; ++i) {
        if (body[i] == 0xc0 || body[i] == 0xdb) {
            wire[size++] = 0xdb;
            wire[size++] = body[i] == 0xc0 ? 0xdc : 0xdd;
        } else wire[size++] = body[i];
    }
    wire[size++] = 0xc0;
    return size;
}

static void frame(void)
{
    uint8_t wire[2 * sizeof packet_body + 3];
    unsigned size = encode_kiss(wire, H9_KISS_DATA, packet_body, sizeof packet_body);
    h9_ble_att_write(wire, 8);
    h9_ble_att_write(wire + 8, size - 8);
}

static void assert_modem_frame(const uint8_t *body, unsigned length)
{
    uint8_t kiss[2 * H9_KISS_MAX_AX25 + 3];
    unsigned size = encode_kiss(kiss, H9_KISS_DATA, body, length);
    assert(modem_length == size + 6);
    assert(!memcmp(modem_wire, "\xc0\xc0\xc0\xc0", 4));
    assert(!memcmp(modem_wire + 4, kiss, size));
    assert(!memcmp(modem_wire + 4 + size, "\xc0\xc0", 2));
}

static void usb_frame(const uint8_t *body, unsigned length)
{
    uint8_t wire[2 * H9_KISS_MAX_AX25 + 3];
    unsigned size = encode_kiss(wire, H9_KISS_DATA, body, length);
    for (unsigned at = 0; at < size; ) {
        unsigned count = size - at > 17 ? 17 : size - at;
        assert(h9_usb_kiss_ingress(wire + at, count, 1) == 1);
        at += count;
    }
}

static void test_usb(void)
{
    unsigned sent_before = sent;
    assert(vm_good && vm.length == 5);
    assert(h9_usb_kiss_mode(0) == 0);
    assert(h9_usb_kiss_mode(1) == 2);
    usb_plugged = 1;
    assert(h9_usb_kiss_ingress(NULL, 0, 1) == 0);
    assert(h9_usb_kiss_mode(1) == 1);
    assert(h9_usb_kiss_ingress(NULL, 0, 2) == 0);
    advance(1);
    assert(link_for(USB_LINK));
    frame();
    advance(2);
    assert(sent == sent_before);

    uint8_t maximum[H9_KISS_MAX_AX25] = { 0 };
    for (unsigned at = 0; at < 70; at += 7) memcpy(maximum + at, packet_body, 7);
    maximum[69] |= 1;
    maximum[72] = 0xf0;
    for (unsigned i = 73; i < 73 + 173; ++i) maximum[i] = i & 1 ? 0xc0 : 0xdb;
    usb_frame(maximum, sizeof maximum);
    advance(2);
    assert(sent == sent_before + 1 && presses == sent && releases == sent);
    assert(modem_length == 511 && airtime > 3000);
    assert_modem_frame(maximum, sizeof maximum);
    maximum[73 + 173] = 0xc0;
    usb_frame(maximum, sizeof maximum);
    advance(2);
    assert(sent == sent_before + 1 && presses == sent && releases == sent);

    B(0xC1B3u) = 1;
    uint8_t expected[2 * H9_KISS_MAX_AX25 + 3];
    unsigned expected_size = encode_kiss(expected, H9_KISS_DATA, maximum, sizeof maximum);
    int decoded;
    assert(h9_ble_modem_frame(maximum, sizeof maximum, &decoded));
    advance(1);
    assert(h9_usb_kiss_ingress(NULL, 0, 1) == 1 && usb_length == 0);
    usb_write_limit = 3;
    assert(h9_usb_kiss_ingress(NULL, 0, 1) == 1 && usb_length == 3);
    assert(link_for(USB_LINK)->notify_offset == 3);
    for (unsigned poll = 0; poll < expected_size && usb_length < expected_size; ++poll) {
        assert(h9_usb_kiss_ingress(NULL, 0, 1) == 1);
        advance(1);
    }
    assert(usb_length == expected_size && !memcmp(usb_wire, expected, expected_size));

    usb_frame(packet_body, sizeof packet_body);
    usb_plugged = 0;
    advance(2);
    assert(!h9_usb_kiss_mode(0) && !CONTROL->link && sent == sent_before + 1);
    usb_plugged = 1;
    assert(h9_usb_kiss_ingress(NULL, 0, 1) == 0);
    advance(2);
    assert(!CONTROL->link && usb_length == expected_size && sent == sent_before + 1);

    const uint8_t delay[] = {0xc0, H9_KISS_TXDELAY, 100, 0xc0};
    assert(h9_usb_kiss_mode(1) == 1);
    assert(h9_usb_kiss_ingress(delay, sizeof delay, 1) == 1);
    unsigned presses_before = presses;
    unplug_prekey = 1;
    usb_frame(packet_body, sizeof packet_body);
    advance(3);
    assert(!usb_plugged && !TX_FLAG && !h9_usb_kiss_mode(0));
    assert(presses == presses_before + 1 && releases == presses && sent == sent_before + 1);
}

static void test_spp_holdoff(void)
{
    enum { SPP = 0x18000 };
    W(0xcf1cu) = SPP;
    B(SPP + 28) = 1;
    advance(1502);
    assert(!ads && !closes);
    B(SPP + 28) = 0;
    B(SPP + 64) = 1;
    advance(1502);
    assert(!ads && !closes);
    B(SPP + 64) = 0;
    advance(1499);
    assert(!ads);
    advance(3);
    assert(ads == 1);
    W(0xcf1cu) = 0;
}

static void control_frame(const uint8_t *body, unsigned length)
{
    uint8_t wire[2 * H9_KISS_MAX_CONTROL + 3];
    h9_ble_att_write(wire, encode_kiss(wire, H9_KISS_CONTROL, body, length));
}

static unsigned set_payload(uint8_t *p, unsigned side, uint32_t rx, uint32_t tx, uint16_t rx_tone,
                            uint16_t tx_tone, unsigned direction, uint32_t offset)
{
    p[0] = H9_CONTROL_SET;
    p[1] = (uint8_t)side;
    h9_control_f10_write(rx, p + 2);
    if (tx) h9_control_f10_write(tx, p + 6);
    else memset(p + 6, 0xff, 4);   /* an empty TX field means simplex */
    p[10] = (uint8_t)rx_tone; p[11] = (uint8_t)(rx_tone >> 8);
    p[12] = (uint8_t)tx_tone; p[13] = (uint8_t)(tx_tone >> 8);
    p[14] = (uint8_t)direction;
    h9_control_f10_write(offset, p + 15);
    return H9_CONTROL_SET_BYTES;
}

static unsigned vfo_fields(uint8_t *f, unsigned side, uint32_t rx, uint32_t tx, uint16_t rx_tone,
                           uint16_t tx_tone, unsigned direction, uint32_t offset)
{
    unsigned n = 0;
    f[n++] = (uint8_t)side;
    h9_control_f10_write(rx, f + n); n += 4;
    h9_control_f10_write(tx, f + n); n += 4;
    f[n++] = (uint8_t)rx_tone; f[n++] = (uint8_t)(rx_tone >> 8);
    f[n++] = (uint8_t)tx_tone; f[n++] = (uint8_t)(tx_tone >> 8);
    f[n++] = (uint8_t)direction;
    h9_control_f10_write(offset, f + n); n += 4;
    return n;
}

static void expect_record(const uint8_t *fields, unsigned length)
{
    uint8_t body[H9_CONTROL_GET_REPLY_BYTES], wire[2 * H9_CONTROL_GET_REPLY_BYTES + 3];
    unsigned n = 0;
    body[n++] = H9_CONTROL_GET_REPLY;
    memcpy(body + n, fields, length);
    n += length;
    unsigned size = encode_kiss(wire, H9_KISS_CONTROL, body, n);
    assert(rx_length == size && !memcmp(rx_wire, wire, size));
    rx_length = 0;
}

static void expect_code(unsigned code)
{
    uint8_t body[] = { H9_CONTROL_SET_REPLY, (uint8_t)code };
    uint8_t wire[2 * sizeof body + 3];
    unsigned size = encode_kiss(wire, H9_KISS_CONTROL, body, sizeof body);
    assert(rx_length == size && !memcmp(rx_wire, wire, size));
    rx_length = 0;
}

static void test_control(void)
{
    enum { A = 0x1950, MODE_A = 0xca2, SHIFT_A = 0xcb0 };
    uint8_t payload[H9_KISS_MAX_CONTROL], fields[H9_CONTROL_FIELDS];
    uint32_t value;

    /* 145.500 simplex in VFO A, as the radio stores it; the side still reports
     * its channel mode in bits 0-1 of the mode byte until a save clears them. */
    memset(partition, 0, sizeof partition);
    h9_control_f10_write(14550000u, partition + A);
    h9_control_f10_write(14550000u, partition + A + 4);
    memset(partition + A + 8, 0xff, 4);
    partition[MODE_A] = 0xa5;
    advance(4);
    rx_length = 0;

    /* A configured PIN without the unlock is refused before any write. */
    unsigned before = refreshes;
    control_frame(payload, set_payload(payload, 0, 14652000u, 0, 0xffff, 0xffff, 0, 0));
    advance(4);
    assert(partition[MODE_A] == 0xa5 && refreshes == before);
    expect_code(H9_CONTROL_LOCKED);

    command("H9PUradio", 9);
    advance(3);
    rx_length = 0;

    control_frame(payload, set_payload(payload, 0, 14652000u, 0, 0xffff, 0xffff, 0, 0));
    advance(4);
    assert(partition[MODE_A] == 0xa4 && refreshes == before + 1 && redraws == 1);
    assert(h9_control_f10_read(partition + A, &value) && value == 14652000u);
    assert(h9_control_f10_read(partition + A + 4, &value) && value == 14652000u);
    assert(partition[A + 8] == 0xff && partition[A + 11] == 0xff && (partition[A + 14] & 3u) == 0);
    expect_code(H9_CONTROL_APPLIED);

    /* The same values again are already stored, so nothing is written. */
    unsigned stored_writes = writes;
    control_frame(payload, set_payload(payload, 0, 14652000u, 0, 0xffff, 0xffff, 0, 0));
    advance(4);
    assert(writes == stored_writes && refreshes == before + 1 && redraws == 1);
    expect_code(H9_CONTROL_APPLIED);

    /* A zero tone is stored as the record's own spelling of "no tone". */
    control_frame(payload, set_payload(payload, 0, 14652000u, 0, 0, 0, 0, 0));
    advance(4);
    assert(partition[A + 8] == 0xff && partition[A + 9] == 0xff && partition[A + 10] == 0xff &&
           partition[A + 11] == 0xff);
    expect_code(H9_CONTROL_APPLIED);

    /* A repeater keeps TX, both tones, the direction and the shift word. */
    control_frame(payload, set_payload(payload, 0, 14760000u, 14700000u, 0x0670, 0x0670, 1, 60000u));
    advance(4);
    assert((partition[A + 14] & 3u) == 1 && partition[A + 8] == 0x70 && partition[A + 10] == 0x70);
    assert(partition[A + 9] == 0x06 && partition[A + 11] == 0x06);
    assert(h9_control_f10_read(partition + SHIFT_A, &value) && value == 60000u);
    expect_code(H9_CONTROL_APPLIED);

    /* The same values in channel mode still need the VFO switch. */
    partition[MODE_A] = 0xa5;
    control_frame(payload, set_payload(payload, 0, 14760000u, 14700000u, 0x0670, 0x0670, 1, 60000u));
    advance(4);
    assert(partition[MODE_A] == 0xa4);
    expect_code(H9_CONTROL_APPLIED);

    /* GET 0xff answers for the side the radio has selected. */
    const uint8_t get[] = { H9_CONTROL_GET, H9_CONTROL_SIDE };
    control_frame(get, sizeof get);
    advance(4);
    vfo_fields(fields, 0, 14760000u, 14700000u, 0x0670, 0x0670, 1, 60000u);
    expect_record(fields, sizeof fields);

    /* A SET during transmission is refused without touching flash or RF. */
    unsigned kept = refreshes, kept_redraws = redraws;
    TX_FLAG = 1;
    stored_writes = writes;
    control_frame(payload, set_payload(payload, 0, 14500000u, 0, 0xffff, 0xffff, 0, 0));
    advance(4);
    TX_FLAG = 0;
    assert(writes == stored_writes && refreshes == kept && redraws == kept_redraws);
    assert(h9_control_f10_read(partition + A, &value) && value == 14760000u);
    expect_code(H9_CONTROL_TX_ACTIVE);

    /* An armed satellite tracker owns both VFOs. */
    W(0x2B8B4u) = 0x54525343u;
    control_frame(payload, set_payload(payload, 1, 14652000u, 0, 0xffff, 0xffff, 0, 0));
    advance(4);
    assert(refreshes == kept);
    expect_code(H9_CONTROL_TRACKING);
    W(0x2B8B4u) = 0;

    /* A refused write leaves the previous frequency and VFO mode in place. */
    fail_writes = 1;
    control_frame(payload, set_payload(payload, 0, 14500000u, 0, 0xffff, 0xffff, 0, 0));
    advance(4);
    assert(h9_control_f10_read(partition + A, &value) && value == 14760000u);
    assert(partition[MODE_A] == 0xa4);
    expect_code(H9_CONTROL_WRITE_FAILED);
    fail_writes = 0;

    /* A full reply queue must hold the command back: running it and failing to
     * reply would rewrite the same record on the next poll. */
    allow_notify = 0;
    control_frame(get, sizeof get);
    control_frame(get, sizeof get);
    advance(4);
    stored_writes = writes;
    kept = refreshes;
    control_frame(payload, set_payload(payload, 0, 14500000u, 0, 0xffff, 0xffff, 0, 0));
    advance(4);
    assert(writes == stored_writes && refreshes == kept);
    allow_notify = 1;
    for (unsigned i = 0; i < 20 && refreshes == kept; ++i) advance(1);
    assert(refreshes == kept + 1 && writes > stored_writes);
    assert(h9_control_f10_read(partition + A, &value) && value == 14500000u);
    advance(20);   /* let the replies that were held finish draining */
    rx_length = 0;

    /* A side with no stored frequency answers zero instead of staying silent. */
    memset(partition, 0, sizeof partition);
    control_frame(get, sizeof get);
    advance(4);
    vfo_fields(fields, 0, 0, 0, 0, 0, 0, 0);
    expect_record(fields, sizeof fields);
}

/* Re-read the PIN record from the VM, as a radio does on power-up. */
static void reload_pin(void)
{
    CONTROL->magic = 0;
    rx_length = 0;
    ++TICK;
    h9_ble_menu_poll();
}

/* The stored PIN record decides whether a SET runs. A missing record is the
 * factory default and leaves SET open. An unreadable or malformed record keeps
 * it locked, as does a configured record until the client unlocks. */
static void test_pin_record_states(void)
{
    enum { A = 0x1950, MODE_A = 0xca2 };
    uint8_t payload[H9_KISS_MAX_CONTROL];
    uint32_t value;

    memset(partition, 0, sizeof partition);
    h9_control_f10_write(14550000u, partition + A);
    partition[MODE_A] = 0xa5;

    /* No record: SET runs. */
    vm_good = 0, vm_missing = 1;
    reload_pin();
    control_frame(payload, set_payload(payload, 0, 14550000u, 0, 0xffff, 0xffff, 0, 0));
    advance(4);
    assert(partition[MODE_A] == 0xa4);
    expect_code(H9_CONTROL_APPLIED);

    /* An unreadable record keeps SET locked and the side untouched. */
    vm_good = 0, vm_missing = 0;
    reload_pin();
    control_frame(payload, set_payload(payload, 0, 14652000u, 0, 0xffff, 0xffff, 0, 0));
    advance(4);
    assert(h9_control_f10_read(partition + A, &value) && value == 14550000u);
    expect_code(H9_CONTROL_LOCKED);

    /* A record that reads back but cannot be validated is locked too. */
    memset(&vm, 0, sizeof vm);
    vm.length = 5;
    vm.version = 1;
    vm_good = 1, vm_missing = 1;
    reload_pin();
    control_frame(payload, set_payload(payload, 0, 14652000u, 0, 0xffff, 0xffff, 0, 0));
    advance(4);
    assert(h9_control_f10_read(partition + A, &value) && value == 14550000u);
    expect_code(H9_CONTROL_LOCKED);

    /* A configured record stays locked until the client unlocks it. */
    vm.magic = 0x4e495048u;   /* PIN_MAGIC */
    memcpy(vm.digits, "radio", 5);
    reload_pin();
    control_frame(payload, set_payload(payload, 0, 14652000u, 0, 0xffff, 0xffff, 0, 0));
    advance(4);
    assert(h9_control_f10_read(partition + A, &value) && value == 14550000u);
    expect_code(H9_CONTROL_LOCKED);

    command("H9PUradio", 9);
    advance(3);
    rx_length = 0;
    control_frame(payload, set_payload(payload, 0, 14652000u, 0, 0xffff, 0xffff, 0, 0));
    advance(4);
    assert(h9_control_f10_read(partition + A, &value) && value == 14652000u);
    expect_code(H9_CONTROL_APPLIED);
}

int main(void)
{
    static const struct h9_runtime_api runtime = { .abi = H9_RUNTIME_ABI, .packet_tx = guarded };
    runtime_prefix.api = &runtime;
    runtime_prefix.features = H9_RUNTIME_PACKET;
    B(0x11C24u) = 1;
    B(0x11AC6u) = 3;
    B(0xC4A0u) = 1;
    W(0x11CFCu) = 0x1E32Cu;
    W(0x1E340u) = 1;
    test_spp_holdoff();

    BLE_HANDLE = 5;
    BLE_STATE = 33;
    current_cccd = 1;
    h9_ble_connected(BLE_HANDLE);
    assert(connects == 1);
    B(0x11AE8u) = 0x7a;
    command("H9I?", 4);
    advance(15);
    assert(rx_length == 213 && !memcmp(rx_wire, "\xc0\x06" "H9PI7A", 8));

    const uint8_t delay[] = {0xc0, H9_KISS_TXDELAY, 100, 0xc0};
    h9_ble_att_write(delay, sizeof delay);
    frame();
    advance(3);
    assert(sent == 1 && presses == 1 && releases == 1 && prekey == 500 && airtime > 900);
    assert_modem_frame(packet_body, sizeof packet_body);

    h9_ble_allow_pin();
    command("H9PSradio", 9);
    for (unsigned i = 0; i < 4; ++i) { ++TICK; h9_ble_menu_poll(); }
    assert(vm_good && vm.length == 5);
    frame();
    advance(2);
    assert(sent == 1);
    command("H9PUradio", 9);
    frame();
    for (unsigned i = 0; i < 4; ++i) { ++TICK; h9_ble_menu_poll(); }
    assert(sent == 1);
    advance(3);
    assert(sent == 2);
    frame();
    advance(2);
    assert(sent == 2);

    test_control();
    test_pin_record_states();

    allow_notify = 0;
    command("H9W?", 4);
    advance(210);
    assert(closes == 1);
    advance(1490);
    assert(ads == 1);
    advance(20);
    assert(ads == 2 && !BLE_HANDLE);
    advance(2);
    assert(!CONTROL->link);
    assert(reply_starts == sent);
    test_usb();
    assert(reply_starts == sent);
    return 0;
}
