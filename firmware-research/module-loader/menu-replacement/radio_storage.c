#include "radio_settings.h"
#include "radio_bluetooth.h"
#include "radio_33cm.h"
#include "radio_rx_options.h"
#include "gnss_units.h"

/* The main-image TX hooks use the cached VM setting. */
#define BAND_STATE (*(volatile uint32_t *)RADIO_33CM_STATE)
#define BAND_REGION (*(const volatile uint8_t *)RADIO_33CM_REGION)
#ifndef RX_OPTIONS
#define RX_OPTIONS (*(volatile uint32_t *)RADIO_RX_OPTIONS_STATE)
#endif

int radio_partition_read(unsigned partition, unsigned offset, void *dst, unsigned length);
int radio_partition_write(unsigned partition, unsigned offset, const void *src, unsigned length);
int radio_vm_read(unsigned key, void *dst, unsigned length);
int radio_vm_write(unsigned key, const void *src, unsigned length);

#ifndef H9_WITHOUT_33CM
static int write_33cm(unsigned enabled)
{
    if (enabled > 1 || (enabled && BAND_REGION > 1)) return RADIO_INVALID;
    uint32_t record;
    uint32_t wanted = enabled ? RADIO_33CM_MAGIC : RADIO_33CM_OFF;
    int length = radio_vm_read(RADIO_33CM_VM_KEY, &record, sizeof record);
    /* The stock VM returns -252 for a missing record. Leave a foreign
     * record intact, including a record with a different length. */
    if (length != -252 &&
        (length != sizeof record || (record != RADIO_33CM_MAGIC && record != RADIO_33CM_OFF)))
        return RADIO_IO_ERROR;
    if (length == -252 || record != wanted) {
        if (radio_vm_write(RADIO_33CM_VM_KEY, &wanted, sizeof wanted) != sizeof wanted ||
            radio_vm_read(RADIO_33CM_VM_KEY, &record, sizeof record) != sizeof record ||
            record != wanted)
            return RADIO_IO_ERROR;
    }
    BAND_STATE = wanted;
    return RADIO_OK;
}
#endif
static const uint8_t option_limit[] = { 2, 4, 2 };
static const uint8_t option_shift[] = { 0, RADIO_RX_TAIL_SHIFT, RADIO_RX_FILTER_SHIFT };
static const uint8_t option_mask[] = { RADIO_RX_SCAN_MASK, RADIO_RX_TAIL_MASK, RADIO_RX_FILTER_MASK };

static int write_rx_option(unsigned which, unsigned value)
{
    if (value > option_limit[which]) return RADIO_INVALID;
    uint32_t current = RADIO_RX_OPTIONS_MAGIC;
    int length = radio_vm_read(RADIO_RX_OPTIONS_VM_KEY, &current, sizeof current);
    if (length == -252) current = RADIO_RX_OPTIONS_MAGIC;
    else if (length != sizeof current || !radio_rx_options_valid(current)) return RADIO_IO_ERROR;
    uint32_t wanted = (current & ~((uint32_t)option_mask[which] << option_shift[which])) |
        ((uint32_t)value << option_shift[which]);
    if (length == -252 || current != wanted) {
        if (radio_vm_write(RADIO_RX_OPTIONS_VM_KEY, &wanted, sizeof wanted) != sizeof wanted ||
            radio_vm_read(RADIO_RX_OPTIONS_VM_KEY, &current, sizeof current) != sizeof current ||
            current != wanted)
            return RADIO_IO_ERROR;
    }
    uint32_t previous = RX_OPTIONS;
    uint32_t changed = previous ^ wanted;
    uint32_t flags = previous & RADIO_RX_RUNTIME;
    if (changed & (RADIO_RX_TAIL_MASK << RADIO_RX_TAIL_SHIFT)) flags |= RADIO_RX_REFRESH_TAIL;
    if (changed & (RADIO_RX_FILTER_MASK << RADIO_RX_FILTER_SHIFT)) flags |= RADIO_RX_REFRESH_FILTER;
    RX_OPTIONS = wanted | flags;
    return RADIO_OK;
}

/* Only the three factory units go in the codeplug. Keep MPH in a Toolbox
 * VM record. Leaving MPH commits the native value before clearing the override. */
static int write_speed(uint8_t value)
{
    if (value > GNSS_MPH) return RADIO_INVALID;
    uint32_t record = 0;
    int size = radio_vm_read(GNSS_SPEED_VM_KEY, &record, sizeof record);
    int owned = size == sizeof record && (record == GNSS_SPEED_NATIVE || record == GNSS_SPEED_MPH);
    if (size < 0 && size != -252) return RADIO_IO_ERROR;
    if (value != GNSS_MPH) {
        uint8_t stored;
        if (radio_partition_read(4, GNSS_SPEED_OFFSET, &stored, 1)) return RADIO_IO_ERROR;
        if (stored != value && (radio_partition_write(4, GNSS_SPEED_OFFSET, &value, 1) ||
            radio_partition_read(4, GNSS_SPEED_OFFSET, &stored, 1) || stored != value))
            return RADIO_IO_ERROR;
        if (!owned || record != GNSS_SPEED_MPH) return RADIO_OK;
    } else if (size != -252 && !owned) return RADIO_IO_ERROR;
    uint32_t wanted = value == GNSS_MPH ? GNSS_SPEED_MPH : GNSS_SPEED_NATIVE;
    if (record == wanted && owned) return RADIO_OK;
    return radio_vm_write(GNSS_SPEED_VM_KEY, &wanted, sizeof wanted) == sizeof wanted &&
           radio_vm_read(GNSS_SPEED_VM_KEY, &record, sizeof record) == sizeof record &&
           record == wanted ? RADIO_OK : RADIO_IO_ERROR;
}

static int read_setting(unsigned offset, void *dst, unsigned length)
{
    if (offset == GNSS_SPEED_OFFSET)
        return length == 1 ? gnss_read_speed(dst) : RADIO_INVALID;
    if (offset == RADIO_33CM_SETTING) {
        if (length != 1) return RADIO_INVALID;
#ifdef H9_WITHOUT_33CM
        *(uint8_t *)dst = 0;
#else
        *(uint8_t *)dst = BAND_REGION <= 1 && BAND_STATE == RADIO_33CM_MAGIC;
#endif
        return RADIO_OK;
    }
    unsigned which = offset - RADIO_RX_SCAN_SETTING;
    if (which < sizeof option_mask) {
        if (length != 1) return RADIO_INVALID;
        uint32_t record = RX_OPTIONS & ~RADIO_RX_RUNTIME;
        *(uint8_t *)dst = radio_rx_options_valid(record) ? (record >> option_shift[which]) & option_mask[which] : 0;
        return RADIO_OK;
    }
    if (offset >= 0x6000) return radio_bt_read(offset, dst, length);
    return radio_partition_read(4, offset, dst, length);
}
static int write_setting(unsigned offset, const void *src, unsigned length)
{
    if (offset == GNSS_SPEED_OFFSET)
        return length == 1 ? write_speed(*(const uint8_t *)src) : RADIO_INVALID;
    if (offset == RADIO_33CM_SETTING) {
#ifdef H9_WITHOUT_33CM
        return RADIO_INVALID;
#else
        if (length != 1) return RADIO_INVALID;
        return write_33cm(*(const uint8_t *)src);
#endif
    }
    unsigned which = offset - RADIO_RX_SCAN_SETTING;
    if (which < sizeof option_mask)
        return length == 1 ? write_rx_option(which, *(const uint8_t *)src) : RADIO_INVALID;
    if (offset >= 0x6000) return radio_bt_write(offset, src, length);
    return radio_partition_write(4, offset, src, length);
}
const struct radio_storage radio_stock_storage = { read_setting, write_setting };
