#include "radio_rx_options.h"

#ifndef RADIO_RX_STATE
#define RADIO_RX_STATE (*(volatile uint32_t *)RADIO_RX_OPTIONS_STATE)
#define APRS_ENABLED (*(const volatile uint8_t *)0xc4a0u)
#define APRS_SIDE (*(const volatile uint8_t *)0xc532u)
#define CURRENT_FREQ (*(const volatile uint32_t *)0x11c8cu)
#define VFO_A_FREQ (*(const volatile uint32_t *)0x11ca0u)
#define VFO_B_FREQ (*(const volatile uint32_t *)0x11ca8u)
#define STOCK_43 (*(volatile uint16_t *)RADIO_RX_STOCK_43)
#define STOCK_4E (*(volatile uint16_t *)RADIO_RX_STOCK_4E)
#define RF_BUSY (*(const volatile uint8_t *)0x11d28u || *(const volatile uint8_t *)0x11b01u)
#endif

int h9_rx_vm_read(unsigned key, void *dst, unsigned size);
void h9_rx_write(unsigned reg, unsigned value);

/* A missing or transient cache affects only these optional RX settings.
 * Keep stock close timing on the channel feeding the separate APRS modem. */
static unsigned aprs_receive(void)
{
    if (APRS_ENABLED != 1) return 0;
    unsigned side = APRS_SIDE;
    if (side == 0) return 0;
    if (side == 1) return CURRENT_FREQ == VFO_A_FREQ;
    if (side == 2) return CURRENT_FREQ == VFO_B_FREQ;
    return 1;
}

#ifdef H9_KISS_REPLY
#include "../ble-kiss/reply_window.h"
#ifndef REPLY_TICK
#define REPLY_TICK (*(const volatile uint32_t *)0x1d8b0u)
#define REPLY_ROUTE (*(const volatile uint8_t *)0x11aecu)
#define REPLY_SCREEN (*(const volatile uint8_t *)0x11ab0u)
#define REPLY_HOME (*(const volatile uint8_t *)0x11ac6u)
#define REPLY_SCAN (*(const volatile uint8_t *)0x11afbu)
#define REPLY_READ(reg) ((unsigned (*)(unsigned))0x01e505feu)(reg)
#endif

enum { REPLY_TICKS = 200, TURNAROUND_TICKS = 20, RF_MODE = 0x30, RX_SETUP = 0xbdf1,
       RX_CLOSED = 0xbdf5, RX_OPEN = 0xbff5, RF_AF = 0x47, AF_MUTE = 0x6040, AF_FM = 0x6140 };

static int reply_channel(void)
{
    return APRS_ENABLED == 1 && APRS_SIDE >= 1 && APRS_SIDE <= 2 &&
           REPLY_ROUTE + 1u == APRS_SIDE && REPLY_SCREEN <= 1 && REPLY_HOME == 3 &&
           !REPLY_SCAN && !RF_BUSY &&
           CURRENT_FREQ && CURRENT_FREQ == (APRS_SIDE == 1 ? VFO_A_FREQ : VFO_B_FREQ);
}

unsigned h9_reply_listening(void)
{
    return H9_REPLY->side && REPLY_TICK - H9_REPLY->started < REPLY_TICKS &&
           H9_REPLY->side == APRS_SIDE && H9_REPLY->frequency == CURRENT_FREQ && reply_channel();
}

/* This hook sees stock's actual RF mode requests, including TX, retunes
 * and native squelch opens. Only substitute the two closed RX modes.
 * Never drive the speaker GPIO or change the carrier/busy detector. */
static void restore_reply_af(void)
{
    if (H9_REPLY->af_muted) {
        H9_REPLY->af_muted = 0;
        if (!RF_BUSY && REPLY_READ(RF_AF) == AF_FM) h9_rx_write(RF_AF, AF_MUTE);
    }
}

static unsigned reply_mode(unsigned value)
{
    if (!H9_REPLY->side) return value;
    H9_REPLY->stock_mode = 0;
    if (value == RX_CLOSED || value == RX_SETUP) {
        if (h9_reply_listening()) {
            H9_REPLY->stock_mode = value;
            return RX_OPEN;
        }
    } else if (value != RX_OPEN) {
        H9_REPLY->side = 0;
        restore_reply_af();
    }
    return value;
}

static void end_reply(void)
{
    H9_REPLY->side = 0;
    unsigned stock = H9_REPLY->stock_mode;
    H9_REPLY->stock_mode = 0;
    if (stock && !RF_BUSY && REPLY_READ(RF_MODE) == RX_OPEN)
        h9_rx_write(RF_MODE, stock);
    restore_reply_af();
}

void h9_reply_poll(unsigned connection)
{
    if (H9_REPLY->side && (connection != H9_REPLY->connection || !h9_reply_listening()))
        end_reply();
    if (!H9_REPLY->pending) return;
    /* Wait briefly if stock is still completing PTT release. A delayed
     * callback after a disconnect, new session or menu must never arm RX. */
    if (H9_REPLY->pending == 1) {
        H9_REPLY->connection = connection;
        H9_REPLY->started = REPLY_TICK;
        H9_REPLY->pending = 2;
    }
    if (!connection || connection != H9_REPLY->connection ||
        REPLY_TICK - H9_REPLY->started >= TURNAROUND_TICKS) {
        H9_REPLY->pending = 0;
        return;
    }
    if (!reply_channel()) return;
    unsigned mode = REPLY_READ(RF_MODE);
    if (mode != RX_SETUP && mode != RX_CLOSED && mode != RX_OPEN) return;
    unsigned af = REPLY_READ(RF_AF);
    if (af != AF_MUTE && af != AF_FM) return;
    H9_REPLY->side = APRS_SIDE;
    H9_REPLY->frequency = CURRENT_FREQ;
    H9_REPLY->started = REPLY_TICK;
    H9_REPLY->pending = 0;
    if (af == AF_MUTE) {
        H9_REPLY->af_muted = 1;
        h9_rx_write(RF_AF, AF_FM);
    }
    if (mode != RX_OPEN) {
        H9_REPLY->stock_mode = mode;
        h9_rx_write(RF_MODE, RX_OPEN);
    }
}
#endif

unsigned h9_rx_close_immediately(void)
{
    return radio_rx_tail_mode(RADIO_RX_STATE) == 4 && !aprs_receive();
}

static unsigned adjusted_register(unsigned reg, unsigned value)
{
    /* BK4819 REG_4E bits 10:9 are the squelch-close delay alone. Leave
     * the open delay, glitch threshold and CTCSS/DCS tail settings alone. */
    if (reg == 0x4e) {
        unsigned mode = radio_rx_tail_mode(RADIO_RX_STATE);
        if (!mode || mode > 4 || aprs_receive()) return value;
        unsigned delay = mode >= 3 ? 0 : 3 - mode;
        return ((value >> 9) & 3) > delay ? (value & ~0x600u) | (delay << 9) : value;
    }
    /* REG_43 bits 11:9 are the weak-signal receive filter. Never change the
     * normal filter, transmit audio filter, or channel bandwidth mode. */
    if (reg == 0x43) {
        unsigned mode = radio_rx_filter_mode(RADIO_RX_STATE);
        if (!mode || mode > 2) return value;
        unsigned width = (value >> 12) & 7;
        if (mode == 1 && width > 2) width = 2;
        if (((value >> 9) & 7) < width) return (value & ~0xe00u) | (width << 9);
    }
    return value;
}

unsigned h9_rx_register(unsigned reg, unsigned value)
{
    /* Capture the value supplied by stock before applying a receive preset.
     * Stock owns both registers and can reprogram either at every retune. */
#ifdef H9_KISS_REPLY
    if (reg == RF_MODE) return reply_mode(value);
    if (reg == RF_AF && H9_REPLY->side) {
        H9_REPLY->af_muted = value == AF_MUTE && h9_reply_listening();
        if (H9_REPLY->af_muted) return AF_FM;
        if (value != AF_FM && value != AF_MUTE) end_reply();
    }
#endif
    if (reg == 0x43) STOCK_43 = value;
    if (reg == 0x4e) STOCK_4E = value;
    return adjusted_register(reg, value);
}

void h9_rx_restore(void)
{
    uint32_t state = RADIO_RX_STATE;
    if (!state) {
        if (h9_rx_vm_read(RADIO_RX_OPTIONS_VM_KEY, &state, sizeof state) != sizeof state ||
            !radio_rx_options_valid(state))
            state = RADIO_RX_OPTIONS_MAGIC;
        if (radio_rx_tail_mode(state)) state |= RADIO_RX_REFRESH_TAIL;
        if (radio_rx_filter_mode(state)) state |= RADIO_RX_REFRESH_FILTER;
        RADIO_RX_STATE = state;
    }
    /* Reapply only after a mode change or when the tuned side changes
     * APRS protection. These two registers receive nonzero stock values. */
    unsigned protected = radio_rx_tail_mode(state) && aprs_receive() ? RADIO_RX_APRS_PROTECTED : 0;
    unsigned refresh = state & (RADIO_RX_REFRESH_TAIL | RADIO_RX_REFRESH_FILTER);
    if ((state & RADIO_RX_APRS_PROTECTED) != protected) refresh |= RADIO_RX_REFRESH_TAIL;
    if (!refresh || RF_BUSY) return;
    RADIO_RX_STATE = (state & ~RADIO_RX_RUNTIME) | protected;
    if ((refresh & RADIO_RX_REFRESH_TAIL) && STOCK_4E)
        h9_rx_write(0x4e, adjusted_register(0x4e, STOCK_4E));
    if ((refresh & RADIO_RX_REFRESH_FILTER) && STOCK_43)
        h9_rx_write(0x43, adjusted_register(0x43, STOCK_43));
}

/* The stock dispatcher finishes the side-button gesture and dequeues it.
 * Queue the normal Scan key behind it so stock retains scan-list, VFO and
 * resume behavior, including when several keypad events arrive together. */
#ifndef PF_BYTE
#define PF_BYTE(address) (*(const volatile uint8_t *)(uintptr_t)(address))
#define PF_ENQUEUE(event) ((void (*)(unsigned))0x01e5257eu)(event)
#endif

void h9_pf_start_scan(void)
{
    const unsigned count = PF_BYTE(0xc3b4);
    /* Stock stores the first PF debounce flag ten bytes after the queue head. */
    if (!count || count >= 10) return;
    switch (PF_BYTE(0xc3b5)) {
    case 44: case 46: /* PF1 short / long */
    case 48: case 50: /* PF2 short / long */
        break;
    default:
        return;
    }
    /* Same operating screen, keypad lock and TX checks as the hold-# shortcut. */
    if (PF_BYTE(0x11ab0) > 1 || PF_BYTE(0x11ac6) != 3 ||
        PF_BYTE(0x11ac2) || PF_BYTE(0x11afb)) return;
    PF_ENQUEUE(24);
}
