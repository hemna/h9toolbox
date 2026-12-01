/* TRACKER: the app's visible module. Menus TRACKER and NAV TO (target,
 * track recording) and the CURRENT screen. The hidden .TRK modules provide
 * Settings, Help, About, Fixed, Radar, Map and Points. */
#include "trk.h"

/* Only the main module initializes state. The hidden screens reuse it. */
static void state_init(void)
{
    struct trk *s = TRK;
    if (s->magic == TRK_MAGIC) return;
    uint8_t *bytes = (uint8_t *)s;
    for (unsigned i = 0; i < sizeof *s; ++i) bytes[i] = 0;
    s->magic = TRK_MAGIC;
    s->cap = MAX_PTS;
    s->zoom = 4;
    s->start_utc = -1;
    s->step_time = 30;
    s->hdg_filter = 1;
}

static void main_label(unsigned i, char *o, void *context)
{
    (void)context;
    static const char *const T[] = { "NAVTO", "RADAR", "MAP", "POINTS", "SETTINGS", "HELP", "ABOUT", TRACKSVR_TITLE };
    put(o, T[i]);
}

static void navto_label(unsigned i, char *o, void *context)
{
    (void)context;
    static const char *const T[5] = { "FIXED", "CURRENT", "START", "PAUSE", "STOP" };
    put(o, i == 3 && TRK->rec == REC_PAUSED ? "RESUME" : T[i]);
}

/* "N 55.75123" */
static void hemi_text(char *d, int32_t micro, char pos, char neg)
{
    *d++ = micro < 0 ? neg : pos;
    *d++ = ' ';
    deg_text(d, micro < 0 ? -micro : micro);
}

static void current(struct trk *s)
{
    char a[16], b[16];
    if (trk_live()) {
        s->tlat = s->lat;
        s->tlon = s->lon;
        s->have_target = 1;
        hemi_text(a, s->lat, 'N', 'S');
        hemi_text(b, s->lon, 'E', 'W');
        trk_msg("<COPIED>", a, b, 0);
        return;
    }
    char *d = put(a, "SATS: ");
    num(d, s->sats, 1);
    d = put(b, "TIME: ");
    if (s->utc[0]) {
        for (unsigned i = 0; i < 6; i++) {
            if (i == 2 || i == 4) *d++ = ':';
            *d++ = s->utc[i];
        }
        *d = 0;
    } else put(d, "--:--:--");
    trk_msg("<NO FIX>", a, b, 0);
}

/* Return 1 when another module was requested. */
static int navto(struct trk *s)
{
    unsigned sel = 0;
    for (;;) {
        int r = menu_run("NAV TO", 5, sel, navto_label, 0);
        if (r < 0) return 0;
        sel = (unsigned)r;
        if (r == 0) { s->screen = SCR_NAVTO; trk_run(".TRK FIXED"); return 1; }
        if (r == 1) current(s);
        else if (r == 2) {
            trk_start();
            trk_msg("<STARTED>", 0, 0, 80);
            trk_run(".TRK RADAR");
            return 1;
        } else if (r == 3) {
            if (s->rec == REC_ON) { s->rec = REC_PAUSED; trk_msg("<PAUSED>", 0, 0, 80); }
            else if (s->rec == REC_PAUSED) {
                s->rec = REC_ON;
                trk_msg("<RESUMED>", 0, 0, 80);
                trk_run(".TRK RADAR");
                return 1;
            } else trk_msg("<STOPPED>", 0, 0, 80);
        } else { s->rec = REC_OFF; trk_msg("<STOPPED>", 0, 0, 80); }
    }
}

unsigned module_main(const struct h9_api *api, unsigned self)
{
    (void)self;
    state_init();
    struct trk *s = trk_open();
    if (!s) return 0;
    s->from = FROM_MENU;
    int32_t lat, lon;
    unsigned source = nav_target_take(H9_REQUEST->name, &lat, &lon);
    if (source != NAV_NONE) {
        if (source == NAV_TRACKER_WAYPOINTS) {
            if (s->return_to != NAV_WAYPOINTS) s->saver_parent = s->return_to + 1u;
            s->return_to = NAV_WAYPOINTS;
        } else {
            s->saver_parent = 0;
            s->return_to = (uint8_t)source;
        }
        s->frame_len = s->escape = s->nmea_len = 0;
        s->tlat = lat;
        s->tlon = lon;
        s->have_target = 1;
        s->show = 0;
        s->screen = SCR_MAIN;
        trk_run(".TRK RADAR");
        return 0;
    }
    if (s->screen == SCR_NAVTO) {
        s->screen = SCR_MAIN;
        if (navto(s)) return 0;
    }
    const char *saver = 0;
    unsigned saver_tag = 0;
    if (nav_module_installed(api, TRACKSVR_MODULE)) {
        saver = TRACKSVR_MODULE;
        saver_tag = sizeof TRACKSVR_MODULE;
    } else if (nav_module_installed(api, TRACKSVR_LEGACY_MODULE)) {
        saver = TRACKSVR_LEGACY_MODULE;
        saver_tag = sizeof TRACKSVR_LEGACY_MODULE;
    }
    unsigned count = saver ? 8u : 7u;
    for (;;) {
        int r = menu_run("TRACKER", count, s->main_sel, main_label, 0);
        if (r < 0) {
            unsigned page = s->return_to;
            s->return_to = NAV_NONE;
            s->frame_len = s->escape = s->nmea_len = 0;
            if (page == NAV_APRS_MAP) trk_run("APRS MAP");
            else if (page == NAV_APRS_INFO) trk_run(".APRS INFO");
            else if (page == NAV_WAYPOINTS && saver) {
                trk_run(saver);
                if (s->saver_parent) {
                    H9_REQUEST->name[saver_tag] = WAYPOINTS_RETURN_TAG;
                    s->return_to = s->saver_parent - 1u;
                    s->saver_parent = 0;
                }
            }
            return 0;
        }
        s->main_sel = (uint8_t)r;
        if (r == 0) { if (navto(s)) return 0; }
        else if (r == 5 || r == 6) {
            s->screen = r == 5 ? SCR_HELP : SCR_ABOUT;
            trk_run(".TRK SETUP");
            return 0;
        }
        else if (r == 7) {
            trk_run(saver);
            if (s->return_to != NAV_WAYPOINTS || s->saver_parent)
                H9_REQUEST->name[saver_tag] = WAYPOINTS_RETURN_TAG;
            return 0;
        }
        else {
            static const char *const NEXT[4] = { ".TRK RADAR", ".TRK MAP", ".TRK POINTS", ".TRK SETUP" };
            trk_run(NEXT[r - 1]);
            return 0;
        }
    }
}
