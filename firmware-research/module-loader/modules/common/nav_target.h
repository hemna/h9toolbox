#ifndef H9_NAV_TARGET_H
#define H9_NAV_TARGET_H

#include "h9mod.h"

#define TRACKER_MODULE "TRACKER"
#define TRACKSVR_MODULE "TRACKSVR"
#define TRACKSVR_LEGACY_MODULE "WAYPOINTS"
#define TRACKSVR_TITLE "TRACKER SAVER"
#define TRACKER_STATE_TOP 0x2B818u
#define TRACKER_STATE_BYTES 1408u
#define TRACKER_STATE_ADDR (TRACKER_STATE_TOP - TRACKER_STATE_BYTES)

enum { NAV_NONE, NAV_APRS_INFO, NAV_APRS_MAP, NAV_WAYPOINTS, NAV_TRACKER_WAYPOINTS };
enum { NAV_PAYLOAD = sizeof TRACKER_MODULE, NAV_TAG = 0x4E, NAV_WAYPOINT_TAG = 0xA4,
       WAYPOINTS_RETURN_TAG = 'T' };

static inline int nav_module_installed(const struct h9_api *api, const char *name)
{
    uint16_t count;
    api->read(&count, api->bundle + 10u, sizeof count);
    if (count > 255u) return 0;
    for (unsigned i = 1; i < count; ++i) {
        struct h9_entry entry;
        api->read(&entry, api->bundle + H9_BUNDLE_HEADER + H9_BUNDLE_ENTRY * i, sizeof entry);
        unsigned j = 0;
        while (j < H9_NAME_BYTES && name[j] && name[j] == entry.name[j]) ++j;
        if (j == H9_NAME_BYTES || name[j] == entry.name[j]) return 1;
    }
    return 0;
}

/* A signed microdegree pair needs 57 bits when each value is offset by
 * its minimum. The remaining seven bits identify the Waypoints request. */
static inline void nav_target_send_waypoint(volatile char name[H9_NAME_BYTES], int32_t lat, int32_t lon, int from_tracker)
{
    volatile uint8_t *p = (volatile uint8_t *)name + NAV_PAYLOAD;
    if (lat < -90000000 || lat > 90000000 || lon < -180000000 || lon > 180000000) {
        p[7] = 0;
        return;
    }
    uint32_t la = (uint32_t)(lat + 90000000), lo = (uint32_t)(lon + 180000000);
    for (unsigned i = 0; i < 3; ++i) p[i] = (uint8_t)(la >> (8 * i));
    p[3] = (uint8_t)((la >> 24) | (lo << 4));
    for (unsigned i = 0; i < 3; ++i) p[4 + i] = (uint8_t)(lo >> (4 + 8 * i));
    p[7] = (uint8_t)(NAV_WAYPOINT_TAG | (from_tracker ? 2u : 0u) | (lo >> 28));
}

/* The menu matches a NUL-terminated name, so TRACKER leaves eight bytes in
 * that name field for this one-time handoff. The GPS recorder uses spare[]. */
static inline void nav_target_send(volatile char name[H9_NAME_BYTES], int32_t lat, int32_t lon, unsigned source)
{
    volatile uint8_t *p = (volatile uint8_t *)name + NAV_PAYLOAD;
    for (unsigned i = 0; i < 3; ++i) {
        p[i] = (uint8_t)((uint32_t)lat >> (i * 8));
        p[3 + i] = (uint8_t)((uint32_t)lon >> (i * 8));
    }
    p[6] = (uint8_t)source;
    p[7] = NAV_TAG;
}

static inline int32_t nav_target_coordinate(const volatile uint8_t *p)
{
    int32_t value = p[0] | (int32_t)p[1] << 8 | (int32_t)p[2] << 16;
    return value < 0x800000 ? value : value - 0x1000000;
}

static inline unsigned nav_target_take(volatile char name[H9_NAME_BYTES], int32_t *lat, int32_t *lon)
{
    const char tracker[] = TRACKER_MODULE;
    for (unsigned i = 0; i < sizeof tracker; ++i)
        if (name[i] != tracker[i]) return NAV_NONE;
    volatile uint8_t *p = (volatile uint8_t *)name + NAV_PAYLOAD;
    if ((p[7] & 0xFCu) == NAV_WAYPOINT_TAG) {
        unsigned source = (p[7] & 2u) ? NAV_TRACKER_WAYPOINTS : NAV_WAYPOINTS;
        uint32_t la = (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)(p[3] & 15u) << 24;
        uint32_t lo = (uint32_t)p[3] >> 4 | (uint32_t)p[4] << 4 | (uint32_t)p[5] << 12 |
                      (uint32_t)p[6] << 20 | (uint32_t)(p[7] & 1u) << 28;
        p[7] = 0;
        if (la > 180000000u || lo > 360000000u) return NAV_NONE;
        *lat = (int32_t)la - 90000000;
        *lon = (int32_t)lo - 180000000;
        return source;
    }
    if (p[7] != NAV_TAG) return NAV_NONE;
    p[7] = 0;
    unsigned source = p[6];
    int32_t la = nav_target_coordinate(p), lo = nav_target_coordinate(p + 3);
    if ((source != NAV_APRS_INFO && source != NAV_APRS_MAP) ||
        la < -540000 || la > 540000 || lo < -1080000 || lo > 1080000) return NAV_NONE;
    *lat = la * 500 / 3;       /* hundredths of a minute to signed microdegrees */
    *lon = lo * 500 / 3;
    return source;
}

#endif
