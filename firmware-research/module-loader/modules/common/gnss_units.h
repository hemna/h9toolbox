#ifndef H9_GNSS_UNITS_H
#define H9_GNSS_UNITS_H
#include <stdint.h>

enum { GNSS_KMH, GNSS_KNOTS, GNSS_MS, GNSS_MPH };
/* Factory speed byte in rw_freq, without the eight-byte programmer header. */
enum { GNSS_SPEED_OFFSET = 0x3069, GNSS_SPEED_VM_KEY = 247 };
enum { GNSS_SPEED_NATIVE = 0x48395300, GNSS_SPEED_MPH = 0x48395301 };

int radio_vm_read(unsigned key, void *dst, unsigned length);
int radio_partition_read(unsigned partition, unsigned offset, void *dst, unsigned length);

static inline int gnss_read_speed(uint8_t *unit)
{
    uint32_t preference;
    if (radio_vm_read(GNSS_SPEED_VM_KEY, &preference, sizeof preference) == sizeof preference &&
        preference == GNSS_SPEED_MPH) {
        *unit = GNSS_MPH;
        return 0;
    }
    int error = radio_partition_read(4, GNSS_SPEED_OFFSET, unit, 1);
    if (!error && *unit > GNSS_MS) *unit = 0xff;
    return error;
}
#endif
