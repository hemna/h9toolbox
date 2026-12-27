/* BR23 wiring for the portable BLE profile. The ATT callback queues data.
 * The stock my_app task owns RF, asynchronous notifications and recovery. */
#include "native.h"
#include "control_protocol.h"
#include "reply_window.h"
#include "ops_protocol.h"
#include "policy.h"
#include "stream.h"
#include "../resident-service/runtime.h"

enum {
    KISS_NOTIFY_HANDLE = 0x19, KISS_CCCD_HANDLE = 0x1a, PIN_VM_KEY = 248,
    CONTROL_MAGIC = 0x32454c42, PIN_MAGIC = 0x4e495048,
    PACKET_EXPIRY = 500, BLE_DISCONNECTED = 5, USB_LINK = UINT16_MAX,
    /* Partition 4, the record the stock refresh loads: 16 bytes per side, the
     * side's mode byte, and the repeater shift the channel preview reads. */
    VFO_PARTITION = 4, VFO_RECORD = 0x1950, VFO_MODE = 0xca2, VFO_SHIFT = 0xcb0
};
/* satshare.h RES_MAGIC, as src/stub.s compares it. */
#define TRACKER_ARMED 0x54525343u

struct pin_record {
    uint32_t magic;
    uint8_t length, digits[H9_OPS_PIN_MAX], version, reserved[2];
};

struct live_link {
    struct h9_kiss_stream stream;
    struct h9_kiss_frame pending;
    uint32_t queued;
    uint16_t handle, generation;
    uint8_t notify_length, notify_offset, send_stalls;
    uint8_t chunk[H9_KISS_NOTIFY_DEFAULT];
    uint8_t tx_wire[H9_KISS_MODEM_BURST];
};

struct control {
    uint32_t magic, last_tick;
    struct live_link *link;
    struct h9_ops_state ops;
    struct h9_ble_watchdog watchdog;
    unsigned packet_airtime;
    unsigned sending;
    uint16_t generation;
    uint8_t pin_ready, usb_mode;
    struct pin_record pin;
};
_Static_assert(sizeof(struct control) <= H9_REPLY_RAM - H9_BLE_CONTROL_RAM, "KISS control overlaps reply state");
_Static_assert(sizeof(struct h9_reply_window) <= H9_BLE_CONTROL_RAM + H9_BLE_CONTROL_BYTES - H9_REPLY_RAM,
               "KISS reply state overlaps channel labels");
#ifndef H9_BLE_HOST
#define reply_poll ((void (*)(unsigned))H9_REPLY_POLL_ADDR)
#else
void reply_poll(unsigned connected);
#endif

#ifndef H9_BLE_HOST
#define CONTROL ((struct control *)H9_BLE_CONTROL_RAM)
#define B(addr) (*(volatile uint8_t *)(uintptr_t)(addr))
#define H(addr) (*(volatile uint16_t *)(uintptr_t)(addr))
#define W(addr) (*(volatile uint32_t *)(uintptr_t)(addr))
#define RUNTIME_PREFIX ((const struct h9_runtime_prefix *)H9_RUNTIME_RAM)
#define LOCK() ((void (*)(void))0x02001634u)()
#define UNLOCK() ((void (*)(void))0x02001650u)()
#endif

#define TICK W(0x1D8B0u)
#define BLE_HANDLE H(0x11B5Au)
#define BLE_STATE B(0x11AD7u)
#define BLE_ENABLED (B(0x11C24u) == 1)
#define PROGRAMMING W(0x11E64u)
#define TX_FLAG B(0x11D28u)
#define SIDE B(0x11B50u)
#define ROUTE B(0x11AECu)
#define TX_SETTING B(0xC533u)
/* satshare.h: SAT_SHARED + the res_magic offset that src/stub.s also reads. */
#define TRACKER W(0x2B8B4u)

void *h9_ble_alloc(unsigned);
void h9_ble_free(void *);
int h9_ble_vm_read(unsigned, void *, unsigned);
int h9_ble_vm_write(unsigned, const void *, unsigned);
void h9_ble_set_state(unsigned);
void h9_ble_advertise(unsigned);
unsigned h9_ble_disconnect(void);
unsigned h9_ble_cccd(unsigned);
int h9_ble_send(unsigned, const uint8_t *, unsigned);
void h9_ble_set_link_parameters(unsigned);
int h9_ble_decode_ax25(const uint8_t *, unsigned, void *);
void h9_ble_write_modem(const uint8_t *, unsigned);
void h9_ble_ptt_press(void);
void h9_ble_ptt_release(unsigned);
unsigned h9_ble_rf_read(unsigned);
void h9_ble_rf_setup(unsigned);
void h9_ble_rf_receive(void);
int h9_ble_partition_read(unsigned, unsigned, void *, unsigned);
int h9_ble_partition_write(unsigned, unsigned, const void *, unsigned);
void h9_ble_redraw(unsigned);
void h9_ble_delay(unsigned);
unsigned h9_usb_kiss_available(void);
unsigned h9_usb_kiss_write(const uint8_t *, unsigned);

static void copy_bytes(uint8_t *dst, const uint8_t *src, unsigned count)
{
    while (count--) *dst++ = *src++;
}

static void initialize(void)
{
    struct control *c = CONTROL;
    h9_ops_init(&c->ops);
    c->pin_ready = 0;
    c->pin.length = 0;
    /* The stock VM reports a missing record as -252, which is the valid factory
     * default: SET and TX stay open. A read error, a short read or a malformed
     * record leaves pin_ready clear, so SET and TX stay locked. */
    int n = h9_ble_vm_read(PIN_VM_KEY, &c->pin, sizeof c->pin);
    if (n == -252) {
        c->pin_ready = 1;
    } else if (n == sizeof c->pin && c->pin.magic == PIN_MAGIC && c->pin.version == 1 &&
               c->pin.length >= H9_OPS_PIN_MIN && c->pin.length <= H9_OPS_PIN_MAX) {
        c->pin_ready = 1;
    }
    c->last_tick = TICK - 1;
    c->packet_airtime = 500;
    c->magic = CONTROL_MAGIC;
}

static uint16_t selected_handle(void) { return CONTROL->usb_mode ? USB_LINK : BLE_HANDLE; }

static int subscribed(uint16_t handle)
{
    if (handle == USB_LINK) return h9_usb_kiss_available();
    return handle && (h9_ble_cccd(KISS_CCCD_HANDLE) & 1u);
}

static struct live_link *link_for(uint16_t handle)
{
    struct live_link *link = CONTROL->link;
    return link && link->handle == handle && link->generation == CONTROL->generation ? link : 0;
}

static void open_link(uint16_t handle)
{
    struct control *c = CONTROL;
    if (c->link || !handle || c->magic != CONTROL_MAGIC || !subscribed(handle) || PROGRAMMING) return;
    unsigned generation = c->generation;
    struct live_link *link = h9_ble_alloc(sizeof *link);
    if (!link) return;
    h9_kiss_stream_reset(&link->stream);
    link->pending.length = link->notify_length = link->notify_offset = link->send_stalls = 0;
    link->handle = handle;
    link->generation = (uint16_t)generation;
    LOCK();
    if (!c->link && selected_handle() == handle && c->generation == generation) {
        c->link = link;
        link = 0;
    }
    UNLOCK();
    if (link) h9_ble_free(link);
}

static void update_link(uint16_t handle, unsigned listening)
{
    LOCK();
    struct live_link *link = CONTROL->link;
    if (link && (!listening || !link_for(handle))) CONTROL->link = 0;
    else link = 0;
    UNLOCK();
    if (link) {
        h9_ble_free(link);
        h9_ops_link_reset(&CONTROL->ops);
    }
    if (listening) open_link(handle);
}

void h9_ble_connected(unsigned handle)
{
    LOCK();
    if (!CONTROL->usb_mode) ++CONTROL->generation;
    UNLOCK();
    h9_ble_set_link_parameters(handle);
}

void h9_ble_att_write(const uint8_t *data, unsigned length)
{
    if (length > 514 || PROGRAMMING || CONTROL->usb_mode) return;
    open_link(BLE_HANDLE);
    LOCK();
    struct live_link *link = link_for(BLE_HANDLE);
    if (link) h9_kiss_stream_receive(&link->stream, data, length);
    UNLOCK();
}

unsigned h9_usb_kiss_mode(unsigned toggle)
{
    struct control *c = CONTROL;
    if (!toggle) return c->usb_mode;
    if (!c->usb_mode && (!h9_usb_kiss_available() || PROGRAMMING)) return 2;
    LOCK();
    c->usb_mode ^= 1;
    ++c->generation;
    UNLOCK();
    return c->usb_mode;
}

unsigned h9_usb_kiss_ingress(const uint8_t *data, unsigned length, unsigned transport)
{
    if (transport != 1 || !CONTROL->usb_mode) return 0;
    if (!h9_usb_kiss_available() || PROGRAMMING) return 1;
    open_link(USB_LINK);
    uint8_t pending[H9_KISS_NOTIFY_DEFAULT];
    unsigned count = 0, generation = 0;
    LOCK();
    struct live_link *link = link_for(USB_LINK);
    if (link) {
        if (length <= 256) h9_kiss_stream_receive(&link->stream, data, length);
        count = link->notify_length - link->notify_offset;
        generation = link->generation;
        copy_bytes(pending, link->chunk + link->notify_offset, count);
    }
    UNLOCK();
    if (count) {
        unsigned sent = h9_usb_kiss_write(pending, count);
        LOCK();
        link = link_for(USB_LINK);
        if (link && link->generation == generation && sent <= count) {
            link->notify_offset += (uint8_t)sent;
            if (link->notify_offset == link->notify_length)
                link->notify_offset = link->notify_length = 0;
        }
        UNLOCK();
    }
    return 1;
}

int h9_ble_modem_frame(const uint8_t *data, unsigned length, void *decoded)
{
    /* Preserve OEM APRS processing even when BLE is off or congested. */
    if (B(0xC1B3u) == 1) {
        LOCK();
        struct live_link *link = link_for(selected_handle());
        if (link) h9_kiss_stream_send(&link->stream, H9_KISS_DATA, data, length);
        UNLOCK();
    }
    return h9_ble_decode_ax25(data, length, decoded);
}

static int reply(void *context, const uint8_t *data, unsigned length)
{
    struct live_link *link = context;
    LOCK();
    int ok = h9_kiss_stream_send(&link->stream, H9_KISS_SET_HARDWARE, data, length);
    UNLOCK();
    return ok;
}

static int control_reply(void *context, const uint8_t *data, unsigned length)
{
    struct live_link *link = context;
    LOCK();
    int ok = h9_kiss_stream_send(&link->stream, H9_KISS_CONTROL, data, length);
    UNLOCK();
    return ok;
}

static int radio_info(void *context, uint8_t out[H9_OPS_INFO_BYTES])
{
    (void)context;
    static const struct { uint32_t address; uint8_t length; } fields[] = {
        {0x11AE8,16}, {0x11B1D,1}, {0x11B50,1}, {0x11B80,2},
        {0x11CA0,16}, {0x120C1,64}, {0x12BA7,1}, {0xC4A0,1}, {0xC532,1}
    };
    LOCK();
    for (unsigned i = 0; i < sizeof fields / sizeof fields[0]; ++i)
        for (unsigned j = 0; j < fields[i].length; ++j) *out++ = B(fields[i].address + j);
    UNLOCK();
    return 1;
}

static int watchdog_info(void *context, struct h9_ops_watchdog *out)
{
    const struct live_link *link = context;
    const struct h9_ble_watchdog *w = &CONTROL->watchdog;
    *out = (struct h9_ops_watchdog){ w->restarts, w->last_state,
        link->send_stalls, w->phase == H9_BLE_WATCH_DISCONNECT_WAIT, TICK };
    return 1;
}

static int pin_configured(void *context)
{
    (void)context;
    return CONTROL->pin_ready ? CONTROL->pin.length != 0 : -1;
}

static int verify_pin(void *context, const uint8_t *pin, unsigned length)
{
    (void)context;
    if (!CONTROL->pin_ready) return -1;
    const struct pin_record *stored = &CONTROL->pin;
    unsigned diff = stored->length ^ length;
    for (unsigned i = 0; i < H9_OPS_PIN_MAX; ++i)
        diff |= stored->digits[i] ^ (i < length ? pin[i] : 0);
    return !diff;
}

static int set_pin(void *context, const uint8_t *pin, unsigned length)
{
    (void)context;
    struct pin_record wanted = { .magic = PIN_MAGIC, .length = (uint8_t)length, .version = 1 };
    struct pin_record readback;
    copy_bytes(wanted.digits, pin, length);
    if (h9_ble_vm_write(PIN_VM_KEY, &wanted, sizeof wanted) != sizeof wanted ||
        h9_ble_vm_read(PIN_VM_KEY, &readback, sizeof readback) != sizeof readback)
        return 0;
    const uint8_t *a = (const uint8_t *)&wanted, *b = (const uint8_t *)&readback;
    for (unsigned i = 0; i < sizeof wanted; ++i) if (a[i] != b[i]) return 0;
    CONTROL->pin = readback;
    CONTROL->pin_ready = 1;
    return 1;
}

void h9_ble_allow_pin(void)
{
    if (CONTROL->magic == CONTROL_MAGIC) h9_ops_enable_pin_setup(&CONTROL->ops, TICK);
}

/* Read one side's stored record. 0xff asks for the selected side. An empty or
 * unreadable word reads as frequency zero, which a client can see; only a
 * partition error fails. */
static int read_vfo(void *context, struct h9_control_vfo *v)
{
    (void)context;
    if (v->side == H9_CONTROL_SIDE) v->side = (uint8_t)(SIDE >> 7);
    uint8_t record[16], shift[4];
    if (h9_ble_partition_read(VFO_PARTITION, VFO_RECORD + 16u * v->side, record,
                              sizeof record)) return 0;
    if (!h9_control_f10_read(record, &v->rx)) v->rx = 0;
    if (!h9_control_f10_read(record + 4, &v->tx)) v->tx = v->rx;
    v->rx_tone = (uint16_t)(record[8] | record[9] << 8);
    v->tx_tone = (uint16_t)(record[10] | record[11] << 8);
    v->direction = record[14] & 3u;
    v->offset = 0;
    if (v->direction &&
        (h9_ble_partition_read(VFO_PARTITION, VFO_SHIFT + 4u * v->side, shift, sizeof shift) ||
         !h9_control_f10_read(shift, &v->offset))) return 0;
    return 1;
}

static int write_checked(unsigned at, const uint8_t *data, unsigned length)
{
    uint8_t verify[16];
    if (h9_ble_partition_write(VFO_PARTITION, at, data, length) ||
        h9_ble_partition_read(VFO_PARTITION, at, verify, length)) return 0;
    for (unsigned i = 0; i < length; ++i) if (verify[i] != data[i]) return 0;
    return 1;
}

/* The scanner's save path, which keeps TX, the shift and both tones: write the
 * side's whole record, force that side to VFO mode, then let stock reload both
 * VFOs and redraw. A side that already holds these values is left alone, and a
 * failed write restores the original record and mode. */
static uint8_t apply_vfo(void *context, struct h9_control_vfo *v)
{
    /* The PIN gates SET here, the only path a SET has. A record that could not
     * be validated leaves pin_ready clear and stays locked. */
    if ((!CONTROL->pin_ready || CONTROL->pin.length) && !h9_ops_unlocked(&CONTROL->ops))
        return H9_CONTROL_LOCKED;
    /* Stock's transmit-state bits: a SET must not retune under an active PTT. */
    if (TX_FLAG || (h9_ble_rf_read(0x30) & 0x4000)) return H9_CONTROL_TX_ACTIVE;
    struct h9_control_vfo now;
    now.side = v->side;
    if (!read_vfo(context, &now)) return H9_CONTROL_WRITE_FAILED;
    v->side = now.side;
    unsigned at = VFO_RECORD + 16u * v->side, mode_at = VFO_MODE + v->side;
    unsigned shift_at = VFO_SHIFT + 4u * v->side;
    uint8_t mode;
    if (h9_ble_partition_read(VFO_PARTITION, mode_at, &mode, 1))
        return H9_CONTROL_WRITE_FAILED;
    /* Re-sending what the side already holds must not erase flash again, but
     * only a side already in VFO mode is really done. */
    if (!(mode & 3u) && now.rx == v->rx && now.tx == v->tx && now.rx_tone == v->rx_tone &&
        now.tx_tone == v->tx_tone && now.direction == v->direction && now.offset == v->offset)
        return H9_CONTROL_APPLIED;
    /* .SAT TRACK rewrites both VFOs and puts the user's back at pass end. */
    if (TRACKER == TRACKER_ARMED) return H9_CONTROL_TRACKING;
    uint8_t original[16], next[16], shift[4], old_shift[4], next_mode;
    if (h9_ble_partition_read(VFO_PARTITION, at, original, sizeof original))
        return H9_CONTROL_WRITE_FAILED;
    copy_bytes(next, original, sizeof next);
    h9_control_f10_write(v->rx, next);
    h9_control_f10_write(v->tx, next + 4);
    next[8] = (uint8_t)v->rx_tone; next[9] = (uint8_t)(v->rx_tone >> 8);
    next[10] = (uint8_t)v->tx_tone; next[11] = (uint8_t)(v->tx_tone >> 8);
    next[14] = (uint8_t)((next[14] & ~3u) | v->direction);
    next_mode = mode & ~3u;
    if (v->offset) {
        if (h9_ble_partition_read(VFO_PARTITION, shift_at, old_shift, sizeof old_shift))
            return H9_CONTROL_WRITE_FAILED;
        h9_control_f10_write(v->offset, shift);
    }
    if (!write_checked(at, next, sizeof next) ||
        (next_mode != mode && !write_checked(mode_at, &next_mode, 1)) ||
        (v->offset && !write_checked(shift_at, shift, sizeof shift))) {
        /* If the record cannot be restored, keep the side in VFO mode so the
         * mode byte and the record still agree. */
        if (write_checked(at, original, sizeof original)) {
            write_checked(mode_at, &mode, 1);
            if (v->offset) write_checked(shift_at, old_shift, sizeof old_shift);
        }
        return H9_CONTROL_WRITE_FAILED;
    }
    h9_ble_rf_setup(0);  /* reloads both VFOs from the saved records */
    h9_ble_redraw(0);
    return H9_CONTROL_APPLIED;
}

static enum h9_kiss_sink_result stage(void *context, uint8_t command,
                                      const uint8_t *data, unsigned length)
{
    struct live_link *link = context;
    link->pending.command = command;
    link->pending.length = (uint16_t)length;
    copy_bytes(link->pending.payload, data, length);
    link->queued = TICK;
    return H9_KISS_ACCEPT;
}

static int rf_available(void)
{
    return !TX_FLAG && B(0x11AB0u) <= 1 && B(0x11AC6u) == 3 && !B(0x11AFBu) &&
           !B(0x11AFEu) && !B(0x11B01u) && !B(0xC3AFu) &&
           W(0x11CFCu) == 0x1E32Cu && W(0x1E340u) &&
           !(h9_ble_rf_read(0x30) & 0x4000) && !(h9_ble_rf_read(0x0c) & 2);
}

static void select_side(unsigned side, unsigned route)
{
    SIDE = (uint8_t)((SIDE & 0x7fu) | side << 7);
    ROUTE = (uint8_t)route;
    h9_ble_rf_setup(0);
    h9_ble_rf_receive();
}

static void stock_packet(const void *data, unsigned length)
{
    struct control *c = CONTROL;
    struct live_link *link = c->link;
    if (!link || link_for(selected_handle()) != link) return;
    unsigned size = h9_kiss_modem_encode(data, length, link->tx_wire, sizeof link->tx_wire);
    if (!size) return;
    unsigned selector = TX_SETTING, side = SIDE >> 7, route = ROUTE;
    if (selector > 4 || route > 1 || (selector < 2 && selector != side)) return;
    unsigned target = selector == 4 ? side : selector & 1u;
    unsigned borrowed = target != side || route != target;
    if (borrowed) {
        select_side(target, target);
        h9_ble_delay(50);
    }
    if (rf_available() && (SIDE >> 7) == target && ROUTE == target) {
        /* Match stock KISS's logical-side, PTT and end sequence. Pass the
         * encoded length unmasked to UART and hold its heap buffer through TX. */
        B(0x11B1Du) = (uint8_t)target;
        h9_ble_ptt_press();
        unsigned delay = c->ops.tx_delay_ms;
        unsigned lead = delay == H9_OPS_RADIO_TX_DELAY ? 0 : h9_packet_prekey_ms(delay);
        if (TX_FLAG && (h9_ble_rf_read(0x30) & 0x4000) && lead) h9_ble_delay(lead);
        if (link_for(selected_handle()) == link && subscribed(link->handle) && TX_FLAG &&
            (h9_ble_rf_read(0x30) & 0x4000)) {
            h9_ble_write_modem(link->tx_wire, size);
            h9_ble_delay(h9_packet_airtime_ms(data, length));
            H9_REPLY->pending = 1;
        }
        h9_ble_ptt_release(0);
        c->sending = 1;
    }
    if (borrowed && !TX_FLAG && !(h9_ble_rf_read(0x30) & 0x4000)) select_side(side, route);
}

static int packet(struct live_link *link, const struct h9_ops_io *io)
{
    struct control *c = CONTROL;
    struct h9_kiss_frame *frame = &link->pending;
    enum h9_ops_tx_result allowed = link->handle == USB_LINK ? H9_OPS_TX_ALLOW : h9_ops_authorize_tx(&c->ops, io);
    if (allowed == H9_OPS_TX_DENY || B(0xC4A0u) != 1 || TX_SETTING > 4) return 1;
    if (allowed == H9_OPS_TX_BUSY || !rf_available()) return 0;
    const struct h9_runtime_api *runtime = RUNTIME_PREFIX->api;
    if (!runtime || runtime->abi != H9_RUNTIME_ABI ||
        !(RUNTIME_PREFIX->features & H9_RUNTIME_PACKET) || !runtime->packet_tx) return 0;
    c->sending = 0;
    runtime->packet_tx(frame->payload, frame->length, stock_packet);
    if (!c->sending) return 0;
    c->sending = 0;
    if (link->handle != USB_LINK) h9_ops_consume_tx(&c->ops);
    return 1;
}

/* Stock calls this after acquiring PTT. The raw KISS helper puts the frame
 * pointer and AX.25 byte count in the first eight bytes of its decoded result. */
unsigned h9_ble_packet_begin(const void *descriptor)
{
    struct { const uint8_t *data; uint16_t length; } const *raw = descriptor;
    struct control *c = CONTROL;
    uint8_t wire[255];  /* old stock parser path retains the previous size limit */
    unsigned size = h9_kiss_modem_encode(raw->data, raw->length, wire, sizeof wire);
    if (!size) return 0;
    c->packet_airtime = h9_packet_airtime_ms(raw->data, raw->length);
    h9_ble_write_modem(wire, size);
    return 1;
}

unsigned h9_ble_packet_airtime(void) { return CONTROL->packet_airtime; }

static int stage_notification(void *context, const uint8_t *data, unsigned length)
{
    struct live_link *link = context;
    copy_bytes(link->chunk, data, length);
    link->notify_length = (uint8_t)length;
    link->notify_offset = 0;
    return 1;
}

static void notify(struct live_link *link)
{
    if (!link->notify_length) {
        LOCK();
        h9_kiss_stream_notify(&link->stream, sizeof link->chunk, link, stage_notification);
        UNLOCK();
    }
    if (!link->notify_length || link->handle == USB_LINK || !link_for(BLE_HANDLE)) return;
    if (h9_ble_send(KISS_NOTIFY_HANDLE, link->chunk, link->notify_length) == 0) {
        link->notify_length = link->send_stalls = 0;
    } else if (link->send_stalls != UINT8_MAX) {
        ++link->send_stalls;
    }
}

static void watchdog(uint32_t now, uint16_t handle, unsigned listening, unsigned stalls)
{
    /* Stock pauses BLE while its Classic serial service is connected. */
    LOCK();
    uint32_t spp = W(0xCF1Cu);
    unsigned spp_connected = spp && (B(spp + 28) || B(spp + 64));
    UNLOCK();
    enum h9_ble_recovery action = h9_ble_watch(&CONTROL->watchdog, now, BLE_ENABLED && !spp_connected,
        PROGRAMMING != 0, handle, BLE_STATE, listening, stalls);
    if (action == H9_BLE_DISCONNECT) h9_ble_disconnect();
    if (action == H9_BLE_RESTART_STALE && BLE_HANDLE == handle && !PROGRAMMING) {
        BLE_HANDLE = 0;
        h9_ble_set_state(BLE_DISCONNECTED);
    }
    if ((action == H9_BLE_ADVERTISE || action == H9_BLE_RESTART_STALE) && !BLE_HANDLE && !PROGRAMMING)
        h9_ble_advertise(1);
}

static void poll(unsigned radio_idle)
{
    struct control *c = CONTROL;
    if (c->magic != CONTROL_MAGIC) initialize();
    uint32_t now = TICK;
    if (now == c->last_tick) {
        if (!radio_idle) reply_poll(0);
        return;
    }
    c->last_tick = now;
    if (c->usb_mode && !h9_usb_kiss_available()) h9_usb_kiss_mode(1);
    uint16_t handle = selected_handle();
    unsigned listening = subscribed(handle);
    update_link(handle, listening);
    struct live_link *link = link_for(handle);
    if (link && !PROGRAMMING) {
        notify(link);
        if (!link->pending.length) {
            LOCK();
            h9_kiss_stream_dispatch(&link->stream, link, stage);
            UNLOCK();
        }
        if (link->pending.length && link_for(selected_handle()) == link) {
            const struct h9_ops_io io = { link, reply, radio_info, watchdog_info,
                pin_configured, set_pin, verify_pin };
            struct h9_kiss_frame *frame = &link->pending;
            int done = now - link->queued >= PACKET_EXPIRY;
            if (!done && frame->command == H9_KISS_DATA) done = radio_idle && packet(link, &io);
            else if (!done && frame->command == H9_KISS_CONTROL) {
                const struct h9_control_io control = { link, control_reply, read_vfo, apply_vfo };
                /* A full reply queue retries the whole command, and a retried
                 * SET writes flash again, so wait for room before running it. */
                if (radio_idle && link->stream.outgoing.count < H9_KISS_SLOTS)
                    done = h9_control_command(&control, frame->payload, frame->length) !=
                           H9_CONTROL_BUSY;
            } else if (!done) done = h9_ops_command(&c->ops, &io, frame->command, frame->payload,
                                                 frame->length, now) != H9_OPS_BUSY;
            if (done) frame->length = 0;
        }
    }
    reply_poll(radio_idle && !PROGRAMMING && link_for(selected_handle()) ? c->generation + 1u : 0);
    if (radio_idle && handle != USB_LINK) watchdog(now, handle, listening, link ? link->send_stalls : 0);
}

void h9_ble_tick(void) { poll(1); }
void h9_ble_menu_poll(void) { poll(0); }
