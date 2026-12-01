#ifndef RADIO_RX_OPTIONS_H
#define RADIO_RX_OPTIONS_H

/* Unified loader owns this word and clears it before the stock task loads
 * the verified VM record. Bit fields are kept in one atomic cache word. */
#define RADIO_RX_OPTIONS_STATE 0x299f4
#define RADIO_RX_STOCK_43 0x299f8
#define RADIO_RX_STOCK_4E 0x299fa
#define RADIO_RX_OPTIONS_VM_KEY 249
#define RADIO_RX_OPTIONS_MAGIC 0x48395200
#define RADIO_RX_SCAN_SETTING 0x6003
#define RADIO_RX_TAIL_SETTING 0x6004
#define RADIO_RX_FILTER_SETTING 0x6005

#define RADIO_RX_SCAN_MASK 3
#define RADIO_RX_TAIL_MASK 7
#define RADIO_RX_FILTER_MASK 3
#define RADIO_RX_TAIL_SHIFT 2
#define RADIO_RX_FILTER_SHIFT 5
#define RADIO_RX_REFRESH_TAIL 0x100
#define RADIO_RX_REFRESH_FILTER 0x400
#define RADIO_RX_APRS_PROTECTED 0x800
#define RADIO_RX_RUNTIME (RADIO_RX_REFRESH_TAIL | RADIO_RX_REFRESH_FILTER | RADIO_RX_APRS_PROTECTED)

#ifndef __ASSEMBLER__
#include <stdint.h>

_Static_assert(!(RADIO_RX_OPTIONS_MAGIC & RADIO_RX_RUNTIME), "RX flags overlap its persistent signature");

static inline unsigned radio_rx_scan_mode(uint32_t record)
{ return record & RADIO_RX_SCAN_MASK; }

static inline unsigned radio_rx_tail_mode(uint32_t record)
{ return (record >> RADIO_RX_TAIL_SHIFT) & RADIO_RX_TAIL_MASK; }

static inline unsigned radio_rx_filter_mode(uint32_t record)
{ return (record >> RADIO_RX_FILTER_SHIFT) & RADIO_RX_FILTER_MASK; }

static inline int radio_rx_options_valid(uint32_t record)
{
    return (record & ~0x7fu) == RADIO_RX_OPTIONS_MAGIC &&
        radio_rx_scan_mode(record) <= 2 && radio_rx_tail_mode(record) <= 4 &&
        radio_rx_filter_mode(record) <= 2;
}

void h9_rx_restore(void);
unsigned h9_rx_register(unsigned reg, unsigned value);
unsigned h9_rx_close_immediately(void);
#endif
#endif
