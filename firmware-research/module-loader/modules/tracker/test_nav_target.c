#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "nav_target.h"

/* Keep the legacy menu.c request comparison when checking the wire format. */
static int legacy_menu_matches(const struct h9_entry *entry,
                               const struct h9_request *request)
{
    unsigned k = 0;
    while (k < H9_NAME_BYTES && entry->name[k] == request->name[k] && entry->name[k]) k++;
    return k == H9_NAME_BYTES || entry->name[k] == request->name[k];
}

static void check_empty(struct h9_request *request)
{
    int32_t lat = 1, lon = 2;
    assert(nav_target_take(request->name, &lat, &lon) == NAV_NONE);
    assert(lat == 1 && lon == 2);
}

int main(void)
{
    static const struct h9_entry tracker = { .name = "TRACKER" };
    static const struct h9_entry other = { .name = "TRACKER PLOT" };
    static const uint32_t recorder[] = { 0x01020304, 0x89abcdef, 0xfedcba98 };
    static const struct {
        int32_t lat, lon, micro_lat, micro_lon;
        unsigned source;
    } accepted[] = {
        { 540000, -1080000, 90000000, -180000000, NAV_APRS_INFO },
        { -540000, 1080000, -90000000, 180000000, NAV_APRS_MAP },
        { -2, 1, -333, 166, NAV_APRS_INFO },
    };
    static const struct {
        int32_t lat, lon;
        unsigned source;
    } rejected[] = {
        { 540001, 0, NAV_APRS_INFO },
        { -540001, 0, NAV_APRS_INFO },
        { 0, 1080001, NAV_APRS_MAP },
        { 0, -1080001, NAV_APRS_MAP },
        { 0, 0, NAV_NONE },
        { 0, 0, 0xff },
    };
    struct h9_request request = { .magic = H9_REQUEST_MAGIC, .name = "TRACKER" };
    memcpy(request.spare, recorder, sizeof recorder);
    check_empty(&request);

    for (size_t i = 0; i < sizeof accepted / sizeof accepted[0]; i++) {
        int32_t lat, lon;
        request.magic = H9_REQUEST_MAGIC;
        nav_target_send(request.name, accepted[i].lat, accepted[i].lon, accepted[i].source);
        assert(request.magic == H9_REQUEST_MAGIC);
        assert(memcmp(request.name, "TRACKER", sizeof "TRACKER") == 0);
        assert(legacy_menu_matches(&tracker, &request));
        assert(!legacy_menu_matches(&other, &request));
        request.magic = 0; /* The menu clears the request before launching the module. */
        assert(nav_target_take(request.name, &lat, &lon) == accepted[i].source);
        assert(lat == accepted[i].micro_lat && lon == accepted[i].micro_lon);
        check_empty(&request);
        assert(memcmp(request.spare, recorder, sizeof recorder) == 0);
    }

    for (size_t i = 0; i < sizeof rejected / sizeof rejected[0]; i++) {
        nav_target_send(request.name, rejected[i].lat, rejected[i].lon, rejected[i].source);
        check_empty(&request);
        assert(request.name[H9_NAME_BYTES - 1] == 0);
    }

    static const int32_t waypoints[][2] = {
        { -90000000, 180000000 }, { 90000000, -180000000 }, { -1234567, 87654321 }, { 0, 0 },
    };
    for (size_t i = 0; i < sizeof waypoints / sizeof waypoints[0]; i++) {
        int32_t lat, lon;
        nav_target_send_waypoint(request.name, waypoints[i][0], waypoints[i][1], 0);
        assert(legacy_menu_matches(&tracker, &request));
        assert(nav_target_take(request.name, &lat, &lon) == NAV_WAYPOINTS);
        assert(lat == waypoints[i][0] && lon == waypoints[i][1]);
        check_empty(&request);
        assert(memcmp(request.spare, recorder, sizeof recorder) == 0);
    }
    int32_t lat, lon;
    nav_target_send_waypoint(request.name, -90000000, 180000000, 1);
    assert(nav_target_take(request.name, &lat, &lon) == NAV_TRACKER_WAYPOINTS);
    assert(lat == -90000000 && lon == 180000000);
    nav_target_send_waypoint(request.name, 90000001, 0, 1);
    check_empty(&request);

    nav_target_send(request.name, 0, 0, NAV_APRS_MAP);
    request.name[sizeof "TRACKER" - 1] = 'X';
    assert(!legacy_menu_matches(&tracker, &request));
    check_empty(&request);
    assert(memcmp(request.spare, recorder, sizeof recorder) == 0);

    puts("nav_target ok");
    return 0;
}
