/* Named waypoint tools adapted from dkxce's Tracker Saver (TDH9Apps, MIT).
 * The H9 Toolbox journal owns separate sectors from earlier Tracker Saver. */
#include "fix_store.h"
#include "waypoint_ui.h"
#include "../tracker/trk.h"

#define NOR_READY (*(const volatile uint16_t *)0x12234u == 0x5AA5u)
#define GPS_VALID (*(const volatile uint8_t *)0x12550u)
#define GPS_LAT (*(const volatile int32_t *)0x12558u)
#define GPS_LON (*(const volatile int32_t *)0x12560u)

static int read_nor(void *ctx, uint32_t address, void *dst, unsigned size)
{
    if (!NOR_READY) return 0;
    ((const struct h9_api *)ctx)->read(dst, address, size);
    return 1;
}

static int program_nor(void *ctx, uint32_t address, const void *src, unsigned size)
{
    (void)ctx;
    if (!NOR_READY || address < WP_SECTOR_A || address >= WP_SECTOR_B + 4096u ||
        size != 16 || address % 16) return 0;
    ((void (*)(const void *, uint32_t, unsigned))0x01E5006Eu)(src, address, size);
    return 1;
}

static int erase_nor(void *ctx, uint32_t address)
{
    (void)ctx;
    if (!NOR_READY || (address != WP_SECTOR_A && address != WP_SECTOR_B)) return 0;
    ((void (*)(uint32_t))0x01E50000u)(address >> 12);
    return 1;
}

static void message(const char *title, const char *body)
{
    screen(title, "PRESS ANY KEY");
    gfx_text(UI_LEFT, 55, body, UI_CELLS, 1, UI_TEXT, UI_BG);
    next_key();
}

static int confirm(const char *title)
{
    screen(title, "MENU YES     BACK CANCEL");
    for (;;) {
        unsigned key = next_key();
        if (key == H9_KEY_MENU) return 1;
        if (key == H9_KEY_BACK) return 0;
    }
}

static char *decimal(char *dst, unsigned value)
{
    if (value >= 100) *dst++ = (char)('0' + value / 100);
    if (value >= 10) *dst++ = (char)('0' + value / 10 % 10);
    *dst++ = (char)('0' + value % 10);
    *dst = 0;
    return dst;
}

static void outcome(enum waypoint_status result)
{
    if (result == WP_OK) return;
    message(TRACKSVR_TITLE, result == WP_FULL ? "WAYPOINT LIST IS FULL" :
            result == WP_LOCKED ? "STORAGE IS READ ONLY" : "SAVE FAILED");
}

static void queue_edit(const struct waypoint_db *db, const struct waypoint *point,
                       unsigned index, int from_tracker)
{
    *WP_DRAFT = (struct waypoint_draft){ .magic = WP_DRAFT_MAGIC, .generation = db->generation,
        .point = *point, .index = (uint16_t)index, .from_tracker = (uint8_t)from_tracker, .state = WP_EDITING };
    request(WAYPOINT_EDITOR);
}

static int list(const struct h9_api *api, struct waypoint_db *db, int writable, int from_tracker)
{
    if (!db->count) { message("SAVED POINTS", "NO SAVED POINTS"); return 0; }
    unsigned selected = 0, top = 0;
    screen("SAVED POINTS", "MENU VIEW    BACK RETURN");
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
        screen("SAVED POINT", writable ? "MENU EDIT  5 NAV  BACK" : "5 NAV        BACK RETURN");
        gfx_text(UI_LEFT, 26, point.name, WP_NAME, 2, UI_TEXT, UI_BG);
        coord_text(coords, point.lat, 0);
        gfx_text(UI_LEFT, 54, coords, UI_CELLS, 1, UI_TEXT, UI_BG);
        coord_text(coords, point.lon, 1);
        gfx_text(UI_LEFT, 70, coords, UI_CELLS, 1, UI_TEXT, UI_BG);
        if (writable) gfx_text(UI_LEFT, 96, "0 DELETE", UI_CELLS, 1, UI_DIM, UI_BG);
        for (;;) {
            key = next_key();
            if (key == H9_KEY_BACK) break;
            if (key == H9_KEY_5) {
                if (!nav_module_installed(api, TRACKER_MODULE)) { message(TRACKSVR_TITLE, "ADD TRACKER TO NAVIGATE"); break; }
                request(TRACKER_MODULE);
                nav_target_send_waypoint(H9_REQUEST->name, point.lat, point.lon);
                return 1;
            }
            if (writable && key == H9_KEY_MENU) {
                queue_edit(db, &point, selected, from_tracker);
                return 1;
            }
            if (writable && key == KEY_0) {
                if (confirm("DELETE WAYPOINT?")) outcome(waypoint_write(db, WP_DELETE, selected, 0));
                break;
            }
        }
        screen("SAVED POINTS", "MENU VIEW    BACK RETURN");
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
        if (s->magic != TRK_MAGIC) return 0;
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
    uint32_t firmware = api->version >= 5 ? api->firmware : 0;
    unsigned version = firmware & 0xFFFFFFu, rc = firmware >> 24;
    struct tsp_io io = { .ctx = (void *)api, .read = read_nor, .program = program_nor, .erase = erase_nor,
                         .sector = { WP_SECTOR_A, WP_SECTOR_B },
                         .ownership_approved = version > 0x00010Au || (version == 0x00010Au && (!rc || rc >= 3)) };
    struct waypoint_db db;
    enum waypoint_status status = waypoint_open(&db, &io);
    int from_tracker = waypoint_route(TRACKSVR_MODULE, sizeof TRACKSVR_MODULE, WAYPOINTS_RETURN_TAG);
    int resume = waypoint_route(TRACKSVR_MODULE, sizeof TRACKSVR_MODULE, WP_RESUME) && WP_DRAFT->magic == WP_DRAFT_MAGIC;
    H9_REQUEST->name[sizeof TRACKSVR_MODULE] = 0;
    WP_DRAFT->magic = 0;
    if (resume) {
        from_tracker = WP_DRAFT->from_tracker != 0;
        if (WP_DRAFT->state == WP_EDIT_SAVE) {
            unsigned index = WP_DRAFT->index;
            enum waypoint_status saved = status;
            if (status == WP_OK) saved = db.generation == WP_DRAFT->generation ?
                waypoint_write(&db, index == WP_MAX ? WP_APPEND : WP_REPLACE, index, &WP_DRAFT->point) : WP_LOCKED;
            if (saved == WP_OK) message(TRACKSVR_TITLE, "POINT SAVED");
            else outcome(saved);
        }
    }
    static const char *const menu[] = { "SAVED POINTS", "SAVE TRACK START", "SAVE LAST TRACK FIX", "SAVE NAV TARGET",
                                       "SAVE GPS / LAST FIX", "ENTER COORDINATES", "CLEAR SAVED POINTS" };
    unsigned selected = 0;
    for (;;) {
        screen(TRACKSVR_TITLE, status == WP_OK ? "MENU SELECT  BACK EXIT" : "STORAGE READ ONLY");
        for (;;) {
            for (unsigned i = 0; i < ROWS; ++i) row(i, i == selected, menu[i]);
            unsigned key = next_key();
            if (key == H9_KEY_BACK) {
                if (from_tracker) request(TRACKER_MODULE);
                return 0;
            }
            if (key == H9_KEY_MENU) break;
            move(key, &selected, ROWS);
        }
        if (!selected) {
            if (list(api, &db, status == WP_OK, from_tracker)) return 0;
        } else if (status != WP_OK) {
            outcome(status);
        } else if (selected == 6) {
            if (db.count && confirm("CLEAR ALL WAYPOINTS?")) outcome(waypoint_write(&db, WP_CLEAR, 0, 0));
        } else {
            struct waypoint point = { .name = { 'P', 'O', 'I', 'N', 'T', ' ', ' ', ' ' } };
            if (!load_coords(api, selected, &point)) message(TRACKSVR_TITLE, "POSITION UNAVAILABLE");
            else { queue_edit(&db, &point, WP_MAX, from_tracker); return 0; }
        }
        status = waypoint_open(&db, &io);
    }
}
