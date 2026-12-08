/* Named waypoint tools adapted from dkxce's Tracker Saver (TDH9Apps, MIT).
 * The H9 Toolbox journal owns separate sectors from earlier Tracker Saver. */
#include "fix_store.h"
#include "waypoint_radio.h"
#include "../tracker/trk.h"

#define GPS_VALID (*(const volatile uint8_t *)0x12550u)
#define GPS_LAT (*(const volatile int32_t *)0x12558u)
#define GPS_LON (*(const volatile int32_t *)0x12560u)

static char *decimal(char *dst, unsigned value)
{
    if (value >= 100) *dst++ = (char)('0' + value / 100);
    if (value >= 10) *dst++ = (char)('0' + value / 10 % 10);
    *dst++ = (char)('0' + value % 10);
    *dst = 0;
    return dst;
}

static void queue_action(const struct waypoint_db *db, unsigned operation, const struct waypoint *point,
                         unsigned index, int from_tracker)
{
    *WP_DRAFT = (struct waypoint_draft){ .magic = WP_DRAFT_MAGIC, .generation = db->generation,
        .index = (uint16_t)index, .from_tracker = (uint8_t)from_tracker, .operation = (uint8_t)operation };
    if (point) WP_DRAFT->point = *point;
    request(WAYPOINT_EDITOR);
}

static int list(const struct h9_api *api, struct waypoint_db *db, const struct waypoint_db *current,
                int writable, int from_tracker, unsigned selected)
{
    int original = db != current;
    const char *title = original ? "ORIGINAL POINTS" : "SAVED POINTS";
    if (!db->count) { message("SAVED POINTS", "NO SAVED POINTS"); return 0; }
    unsigned top = 0;
    screen(title, "MENU VIEW    BACK RETURN");
    while (db->count) {
        if (selected >= db->count) selected = db->count - 1;
        if (top > selected) top = selected;
        if (selected >= top + ROWS) top = selected - ROWS + 1;
        for (unsigned i = 0; i < ROWS; ++i) {
            char label[WP_NAME + 6] = { 0 };
            struct waypoint p;
            if (waypoint_get(db, top + i, &p)) {
                char *d = decimal(label, top + i + 1);
                *d++ = ' ';
                for (unsigned j = 0; j < WP_NAME; ++j) *d++ = p.name[j];
                *d = 0;
            }
            row(i, top + i == selected, label);
        }
        unsigned key = next_key();
        if (key == H9_KEY_BACK) break;
        if (key != H9_KEY_MENU) { move(key, &selected, db->count); continue; }
        struct waypoint point;
        if (!waypoint_get(db, selected, &point)) { message(TRACKSVR_TITLE, "POINT UNREADABLE"); return 0; }
        char coords[14];
        screen("SAVED POINT", writable ? (original ? "MENU COPY  5 NAV  BACK" : "MENU EDIT  5 NAV  BACK") : "5 NAV        BACK RETURN");
        gfx_text(UI_LEFT, 26, point.name, WP_NAME, 2, UI_TEXT, UI_BG);
        coord_text(coords, point.lat, 0);
        gfx_text(UI_LEFT, 54, coords, UI_CELLS, 1, UI_TEXT, UI_BG);
        coord_text(coords, point.lon, 1);
        gfx_text(UI_LEFT, 70, coords, UI_CELLS, 1, UI_TEXT, UI_BG);
        if (writable && !original) gfx_text(UI_LEFT, 96, "0 DELETE", UI_CELLS, 1, UI_DIM, UI_BG);
        for (;;) {
            key = next_key();
            if (key == H9_KEY_BACK) break;
            if (key == H9_KEY_5) {
                if (!nav_module_installed(api, TRACKER_MODULE)) { message(TRACKSVR_TITLE, "ADD TRACKER TO NAVIGATE"); break; }
                request(TRACKER_MODULE);
                /* Older Tracker builds understand the original waypoint tag. */
                nav_target_send_waypoint(H9_REQUEST->name, point.lat, point.lon, from_tracker && TRK->magic == TRK_MAGIC);
                return 1;
            }
            if (writable && key == H9_KEY_MENU) {
                queue_action(current, original ? WP_APPEND : WP_REPLACE, &point, selected, from_tracker);
                return 1;
            }
            if (writable && !original && key == KEY_0) {
                queue_action(db, WP_DELETE, 0, selected, from_tracker);
                return 1;
            }
        }
        screen(title, "MENU VIEW    BACK RETURN");
    }
    return 0;
}

static int load_coords(const struct h9_api *api, unsigned source, struct waypoint *p)
{
    const struct trk *s = TRK;
    if (source == 5) return 1;
    if (source == 4) {
        if (GPS_VALID) { p->lat = GPS_LAT; p->lon = GPS_LON; }
        else if (!NOR_READY || !fix_load_micro(api->read, &p->lat, &p->lon)) return 0;
    } else {
        if (s->magic != TRK_MAGIC) {
            /* The previous Toolbox Tracker has the same prefix through slon. */
            s = (const struct trk *)0x2B368u;
            if (s->magic != 0x334B5254u) return 0;
        }
        if (source == 1 && s->has_start) { p->lat = s->slat; p->lon = s->slon; }
        else if (source == 2 && s->have_fix) { p->lat = s->lat; p->lon = s->lon; }
        else if (source == 3 && s->have_target) { p->lat = s->tlat; p->lon = s->tlon; }
        else return 0;
    }
    return p->lat >= -90000000 && p->lat <= 90000000 && p->lon >= -180000000 && p->lon <= 180000000;
}

unsigned module_main(const struct h9_api *api, unsigned self)
{
    (void)self;
    struct tsp_io io = waypoint_io(api);
    struct waypoint_db db;
    enum waypoint_status status = waypoint_open(&db, &io);
    int from_tracker = waypoint_route(TRACKSVR_MODULE, sizeof TRACKSVR_MODULE, WAYPOINTS_RETURN_TAG);
    int resume = waypoint_route(TRACKSVR_MODULE, sizeof TRACKSVR_MODULE, WP_RESUME) && WP_DRAFT->magic == WP_DRAFT_MAGIC;
    H9_REQUEST->name[sizeof TRACKSVR_MODULE] = 0;
    WP_DRAFT->magic = 0;
    if (resume) {
        from_tracker = WP_DRAFT->from_tracker != 0;
        if (WP_DRAFT->operation == WP_DELETE && db.count &&
            list(api, &db, &db, status == WP_OK, from_tracker, WP_DRAFT->index)) return 0;
    }
    if (!resume && status == WP_REPAIRABLE) {
        queue_action(&db, WP_RECOVERING, 0, 0, from_tracker);
        return 0;
    }
    struct waypoint_db legacy;
    waypoint_legacy_open(&legacy, &io);
    static const char *const menu[] = { "SAVED POINTS", "SAVE TRACK START", "SAVE LAST TRACK FIX", "SAVE NAV TARGET",
                                       "SAVE GPS / LAST FIX", "ENTER COORDINATES", "CLEAR SAVED POINTS", "ORIGINAL POINTS" };
    unsigned selected = 0;
    for (;;) {
        screen(TRACKSVR_TITLE, status == WP_OK ? "MENU SELECT  BACK EXIT" : "STORAGE READ ONLY");
        for (;;) {
            unsigned top = selected >= ROWS ? selected - ROWS + 1 : 0;
            for (unsigned i = 0; i < ROWS; ++i) row(i, top + i == selected, menu[top + i]);
            unsigned key = next_key();
            if (key == H9_KEY_BACK) {
                if (from_tracker) request(TRACKER_MODULE);
                return 0;
            }
            if (key == H9_KEY_MENU) break;
            move(key, &selected, ROWS + (legacy.count != 0));
        }
        if (!selected || selected == 7) {
            struct waypoint_db *source = selected == 7 || (db.active < 0 && legacy.count) ? &legacy : &db;
            if (list(api, source, &db, status == WP_OK, from_tracker, 0)) return 0;
        } else if (status != WP_OK) {
            outcome(status);
        } else if (selected == 6) {
            if (db.count) {
                queue_action(&db, WP_CLEAR, 0, 0, from_tracker);
                return 0;
            }
        } else {
            struct waypoint point = { .name = { 'P', 'O', 'I', 'N', 'T', ' ', ' ', ' ' } };
            if (!load_coords(api, selected, &point)) message(TRACKSVR_TITLE, "POSITION UNAVAILABLE");
            else { queue_action(&db, WP_APPEND, &point, 0, from_tracker); return 0; }
        }
        status = waypoint_open(&db, &io);
    }
}
