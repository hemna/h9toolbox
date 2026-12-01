/* Coordinate and name editors for Tracker Saver. The draft is kept in module RAM. */
#include "waypoint_radio.h"
#include "../tracker/trk.h"

static int coord_edit(int32_t *value, int longitude)
{
    char text[14];
    coord_text(text, *value, longitude);
    unsigned integer = longitude ? 3 : 2, last = integer + 8, cursor = 2;
    screen(longitude ? "LONGITUDE" : "LATITUDE", "MENU SAVE    BACK CANCEL");
    gfx_text(UI_LEFT, 93, "0-9 ENTER   UP/DOWN MOVE", UI_CELLS, 1, UI_DIM, UI_BG);
    for (;;) {
        gfx_text(UI_LEFT, 40, text, UI_CELLS, 2, UI_EDIT, UI_BG);
        gfx_fill(0, 59, H9_WIDTH, 2, UI_BG);
        gfx_fill(UI_LEFT + cursor * 12, 59, 12, 2, UI_HINT);
        unsigned key = next_key();
        if (key == H9_KEY_BACK) return 0;
        if (key == H9_KEY_MENU) {
            int32_t micro = 0;
            for (unsigned i = 2; i <= last; ++i)
                if (text[i] != '.') micro = micro * 10 + (text[i] - '0');
            if (micro <= (longitude ? 180000000 : 90000000)) {
                *value = text[0] == 'W' || text[0] == 'S' ? -micro : micro;
                return 1;
            }
            gfx_text(UI_LEFT, 74, "OUT OF RANGE", UI_CELLS, 1, UI_DANGER, UI_BG);
        } else if (key == H9_KEY_UP) {
            cursor = cursor == 0 ? last : cursor == 2 ? 0 : cursor - 1;
            if (text[cursor] == '.') --cursor;
        } else if (key == H9_KEY_DOWN) {
            cursor = cursor == last ? 0 : cursor == 0 ? 2 : cursor + 1;
            if (text[cursor] == '.') ++cursor;
        } else if (key >= 2 && key <= 11) {
            if (cursor == 0) {
                text[0] = longitude ? (text[0] == 'E' ? 'W' : 'E') : (text[0] == 'N' ? 'S' : 'N');
                cursor = 2;
            } else {
                text[cursor] = (char)('0' + key - 2);
                if (cursor < last && text[++cursor] == '.') ++cursor;
            }
        }
    }
}

static int name_edit(char name[WP_NAME])
{
    static const char *const letters[] = { " 0", "1-./", "ABC2", "DEF3", "GHI4", "JKL5", "MNO6", "PQRS7", "TUV8", "WXYZ9" };
    char text[WP_NAME + 1];
    for (unsigned i = 0; i < WP_NAME; ++i) text[i] = name[i];
    text[WP_NAME] = 0;
    unsigned cursor = 0, last = 0, tap = 0;
    uint32_t last_tick = 0;
    screen("WAYPOINT NAME", "MENU SAVE    BACK CANCEL");
    gfx_text(UI_LEFT, 93, "0-9 TAP    * / # MOVE", UI_CELLS, 1, UI_DIM, UI_BG);
    for (;;) {
        gfx_text(UI_LEFT, 40, text, WP_NAME, 2, UI_EDIT, UI_BG);
        gfx_fill(0, 59, H9_WIDTH, 2, UI_BG);
        gfx_fill(UI_LEFT + cursor * 12, 59, 12, 2, UI_HINT);
        unsigned key = next_key();
        if (key == H9_KEY_BACK) return 0;
        if (key == H9_KEY_MENU) {
            unsigned used = 0;
            for (unsigned i = 0; i < WP_NAME; ++i) used |= text[i] != ' ';
            if (used) {
                for (unsigned i = 0; i < WP_NAME; ++i) name[i] = text[i];
                return 1;
            }
            gfx_text(UI_LEFT, 74, "ENTER A NAME", UI_CELLS, 1, UI_DANGER, UI_BG);
        } else if (key >= 2 && key <= 11) {
            uint32_t now = TICK;
            const char *choices = letters[key - 2];
            if (key == last && now - last_tick < 50u) {
                ++tap;
                if (!choices[tap]) tap = 0;
            } else {
                if (last && cursor + 1 < WP_NAME) ++cursor;
                tap = 0;
            }
            text[cursor] = choices[tap];
            last = key;
            last_tick = now;
        } else if (key == KEY_STAR || key == KEY_HASH) {
            if (key == KEY_STAR && cursor) --cursor;
            if (key == KEY_HASH && cursor + 1 < WP_NAME) ++cursor;
            last = 0;
        }
    }
}

static int edit_point(struct waypoint *point)
{
    unsigned selected = 0;
    screen("EDIT WAYPOINT", "MENU SELECT  BACK CANCEL");
    for (;;) {
        char coords[14];
        for (unsigned i = 0; i < 4; ++i) {
            static const char *const label[] = { "NAME", "LAT", "LON", "SAVE POINT" };
            row(i, i == selected, label[i]);
            if (i == 3) break;
            const char *value = point->name;
            if (i) { coord_text(coords, i == 1 ? point->lat : point->lon, i == 2); value = coords; }
            gfx_text(68, ROW_Y + i * ROW_H + 2, value, i ? 12 : WP_NAME, 1, UI_HINT,
                     i == selected ? UI_RULE : UI_BG);
        }
        unsigned key = next_key();
        if (key == H9_KEY_BACK) return 0;
        if (key == H9_KEY_MENU) {
            if (selected == 3) return 1;
            if (!selected) name_edit(point->name);
            else coord_edit(selected == 1 ? &point->lat : &point->lon, selected == 2);
            screen("EDIT WAYPOINT", "MENU SELECT  BACK CANCEL");
        } else move(key, &selected, 4);
    }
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

unsigned module_main(const struct h9_api *api, unsigned self)
{
    (void)self;
    struct waypoint_draft *draft = WP_DRAFT;
    if (draft->magic != WP_DRAFT_MAGIC || draft->operation > WP_RECOVERING) return 0;
    static const char *const questions[] = { "DELETE WAYPOINT?", "CLEAR ALL WAYPOINTS?", "RECOVER PARTIAL SAVE?" };
    int editing = draft->operation == WP_APPEND || draft->operation == WP_REPLACE;
    if (editing ? edit_point(&draft->point) : confirm(questions[draft->operation - WP_DELETE])) {
        struct tsp_io io = waypoint_io(api);
        struct waypoint_db db;
        enum waypoint_status result = waypoint_open(&db, &io);
        if (db.generation != draft->generation) result = WP_LOCKED;
        else if (draft->operation == WP_RECOVERING) result = waypoint_recover(&db);
        else if (result == WP_OK)
            result = waypoint_write(&db, (enum waypoint_operation)draft->operation, draft->index, &draft->point);
        if (result == WP_OK && editing) message(TRACKSVR_TITLE, "POINT SAVED");
        else outcome(result);
    }
    request(TRACKSVR_MODULE);
    H9_REQUEST->name[sizeof TRACKSVR_MODULE] = WP_RESUME;
    return 0;
}
