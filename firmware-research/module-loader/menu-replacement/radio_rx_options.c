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
