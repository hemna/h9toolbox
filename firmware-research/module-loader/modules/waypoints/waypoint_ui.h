#ifndef H9_WAYPOINT_UI_H
#define H9_WAYPOINT_UI_H

#include "app_theme.h"
#include "nav_target.h"
#include "waypoint_store.h"

enum { ROW_Y = 22, ROW_H = 13, ROWS = 7 };

#define WAYPOINT_EDITOR ".WPT EDIT"
enum { WP_DRAFT_MAGIC = 0x54505748u, WP_DRAFT_BYTES = 32, WP_RESUME = 'E' };
enum { WP_EDITING, WP_EDIT_CANCEL, WP_EDIT_SAVE };
struct waypoint_draft {
    uint32_t magic, generation;
    struct waypoint point;
    uint16_t index;
    uint8_t from_tracker, state;
};
_Static_assert(sizeof(struct waypoint_draft) <= WP_DRAFT_BYTES, "Waypoint draft exceeds reserved RAM");
#define WP_DRAFT ((struct waypoint_draft *)(TRACKER_STATE_ADDR - WP_DRAFT_BYTES))

static inline int waypoint_route(const char *name, unsigned size, char tag)
{
    for (unsigned i = 0; i < size; ++i) if (H9_REQUEST->name[i] != name[i]) return 0;
    return H9_REQUEST->name[size] == tag;
}

static inline unsigned next_key(void)
{
    gfx_wait_release();
    for (;;) {
        unsigned key = h9_key();
        h9_delay(10);
        if (key && key == h9_key()) return key;
    }
}

static inline void screen(const char *title, const char *hint)
{
    gfx_fill(0, 0, H9_WIDTH, H9_HEIGHT, UI_BG);
    ui_title(title);
    ui_footer(hint);
}

static inline void coord_text(char out[14], int32_t value, int longitude)
{
    unsigned integer = longitude ? 3 : 2;
    unsigned micro = (unsigned)(value < 0 ? -value : value);
    out[0] = longitude ? (value < 0 ? 'W' : 'E') : (value < 0 ? 'S' : 'N');
    out[1] = ' ';
    unsigned end = integer + 9;
    out[end] = 0;
    for (unsigned i = end; i-- > 2;) {
        if (i == integer + 2) out[i] = '.';
        else { out[i] = (char)('0' + micro % 10); micro /= 10; }
    }
}

static inline void row(unsigned r, int selected, const char *text)
{
    uint16_t bg = selected ? UI_RULE : UI_BG;
    unsigned y = ROW_Y + r * ROW_H;
    gfx_fill(0, y, H9_WIDTH, ROW_H, bg);
    gfx_text(UI_LEFT, y + 2, text, UI_CELLS, 1, UI_TEXT, bg);
}

static inline int move(unsigned key, unsigned *selection, unsigned count)
{
    if (key == H9_KEY_UP) *selection = *selection ? *selection - 1 : count - 1;
    else if (key == H9_KEY_DOWN) *selection = *selection + 1 < count ? *selection + 1 : 0;
    else return 0;
    return 1;
}

static inline void request(const char *name)
{
    volatile struct h9_request *rq = H9_REQUEST;
    unsigned i = 0;
    for (; i < H9_NAME_BYTES && name[i]; ++i) rq->name[i] = name[i];
    for (; i < H9_NAME_BYTES; ++i) rq->name[i] = 0;
    rq->magic = H9_REQUEST_MAGIC;
}

#endif
