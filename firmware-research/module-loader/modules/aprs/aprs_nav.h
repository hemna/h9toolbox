#ifndef H9_APRS_NAV_H
#define H9_APRS_NAV_H

#include "aprs_core.h"
#include "nav_target.h"

static inline int aprs_navigate(const struct h9_api *api, unsigned index, unsigned source)
{
    if (index >= A->count) return 0;
    const struct station *station = &A->st[index];
    if (!station->has_pos || station->lat < -540000 || station->lat > 540000 ||
        station->lon < -1080000 || station->lon > 1080000) return 0;
    if (!aprs_go(api, TRACKER_MODULE)) {
        aprs_line(FOOT_Y, "ADD TRACKER IN APP MANAGER", UI_HINT, UI_BG);
        return 0;
    }
    nav_target_send(H9_REQUEST->name, station->lat, station->lon, source);
    /* Restore the voice side before leaving APRS, even if Tracker fails to load.
     * Returning through aprs_open starts with a fresh modem frame. */
    aprs_close();
    A->switching = 0;
    return 1;
}

#endif
