/* TRACKER: the app's visible module. Menus TRACKER and NAV TO (target,
 * track recording), the CURRENT screen, HELP and ABOUT; Settings, Fixed, Radar,
 * Map and Points are the hidden .TRK modules. */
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
    s->show = -1;
    s->start_utc = -1;
    s->step_time = 30;
    s->hdg_filter = 1;
}

static void main_label(unsigned i, char *o)
{
    static const char *const T[] = { "NAVTO", "RADAR", "MAP", "POINTS", "SETTINGS", "HELP", "ABOUT", TRACKSVR_TITLE };
    put(o, T[i]);
}

static void navto_label(unsigned i, char *o)
{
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

/* Lines starting with a space are white, the rest yellow headings. */
static void text_page(const char *title, const char *const *t, unsigned n)
{
    gfx_fill(0, 0, H9_WIDTH, H9_HEIGHT, GFX_BLACK);
    menu_title(title);
    for (unsigned i = 0; i < n; i++)
        gfx_text(4, 12 + i * 9, t[i], 26, 1, t[i][0] == ' ' ? GFX_WHITE : GFX_YELLOW, GFX_BLACK);
    while (!trk_key()) { trk_service(); h9_delay(10); }
}

static void help(void)
{
    static const char *const H[] = {
        "RADAR", " UP/DN   MAP", " 5       POINTS", " 0       FULL / SPLIT", " *       N-E-S-W/12/36",
        "MAP", " UP/DN   RADAR", " 5       POINTS", " 0       FULL / SPLIT", " * / #   SCALE -/+",
        "BOTH", " MENU    REC/PAUSE/RESUME", " BACK    TRACKER MENU" };
    text_page("HELP", H, sizeof H / sizeof H[0]);
}

static void about(void)
{
    static const char *const A[] = {
        "TRACKER FOR H9 TOOLBOX",
        " THANK YOU, DKXCE",
        " ORIGINAL TRACKER: MIT",
        " GITHUB.COM/DKXCE/TDH9APPS" };
    text_page("ABOUT", A, sizeof A / sizeof A[0]);
}

/* 1 when another module was requested */
static int navto(struct trk *s)
{
    unsigned sel = 0;
    for (;;) {
        int r = menu_run("NAV TO", 5, sel, navto_label);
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
        s->return_to = (uint8_t)source;
        s->frame_len = s->escape = s->nmea_len = 0;
        s->tlat = lat;
        s->tlon = lon;
        s->have_target = 1;
        s->show = -1;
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
        int r = menu_run("TRACKER", count, s->main_sel, main_label);
        if (r < 0) {
            unsigned page = s->return_to;
            s->return_to = NAV_NONE;
            s->frame_len = s->escape = s->nmea_len = 0;
            if (page == NAV_APRS_MAP) trk_run("APRS MAP");
            else if (page == NAV_APRS_INFO) trk_run(".APRS INFO");
            else if (page == NAV_WAYPOINTS && saver) trk_run(saver);
            return 0;
        }
        s->main_sel = (uint8_t)r;
        if (r == 0) { if (navto(s)) return 0; }
        else if (r == 5) help();
        else if (r == 6) about();
        else if (r == 7) {
            trk_run(saver);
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
