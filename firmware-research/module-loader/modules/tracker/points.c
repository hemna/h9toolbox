/* .TRK POINTS: recorded points, each with the distance and time from the
 * start of tracking; Up / Down wrap. Menu on a point opens POINT (number,
 * distance, elapsed, clock time, distance from here, SHOW on the map,
 * NAVIGATE to it). Back returns to the Radar / Map it was opened from with
 * key 5, otherwise to TRACKER. */
#include "trk.h"

struct point_list { uint32_t first; int has_start; };
struct point_detail { unsigned number; uint32_t elapsed, distance; int32_t lat, lon; };

/* Rows keep their identity while the recorder evicts points. */
static unsigned point_index(const struct point_list *list, unsigned row)
{
    return list->first + row - (unsigned)list->has_start - TRK->dropped;
}

static void point_row(unsigned i, char *o, void *context)
{
    const struct point_list *list = context;
    if (list->has_start && i == 0) { put(o, "START POINT"); return; }
    unsigned p = point_index(list, i);
    if (p >= TRK->count) { put(o, "<EXPIRED>"); return; }
    o = km_text(o, trk_point_dist(p));
    o = put(o, "KM ");
    time_text(o, TRK->p_t[p]);
}

static char *clock_text(char *o, int32_t t)
{
    if (t < 0) return put(o, "--:--:--");
    o = num(o, (unsigned)(t / 3600), 2);
    *o++ = ':';
    o = num(o, (unsigned)(t / 60 % 60), 2);
    *o++ = ':';
    return num(o, (unsigned)(t % 60), 2);
}

static void point_item(unsigned i, char *o, void *context)
{
    const struct point_detail *point = context;
    if (i == 0) {
        if (point->number) num(put(o, "NUMBER "), point->number, 1);
        else put(o, "START POINT");
    } else if (i == 1) put(km_text(put(o, "DIST "), point->distance), "KM");
    else if (i == 2) time_text(put(o, "ELAPSED "), point->elapsed);
    else if (i == 3) clock_text(put(o, "TIME "), trk_point_clock(point->elapsed));
    else if (i == 4) {
        o = put(o, "EST DIST ");
        if (TRK->have_fix) put(km_text(o, nav_range(TRK->lat, TRK->lon, point->lat, point->lon, 0)), "KM");
        else put(o, "---");
    } else if (i == 5) put(o, point->number ? "SHOW" : "SHOW ---");
    else put(o, "NAVIGATE");
}

static void leave(const struct trk *s)
{
    trk_run(s->from == FROM_RADAR ? ".TRK RADAR" : s->from == FROM_MAP ? ".TRK MAP" : "TRACKER");
}

unsigned module_main(const struct h9_api *api, unsigned self)
{
    (void)api; (void)self;
    struct trk *s = trk_open();
    if (!s) return 0;
    if (!s->count) {
        trk_msg("<NO POINTS>", 0, 0, 100);
        leave(s);
        return 0;
    }
    for (;;) {
        struct point_list list = { s->dropped, s->count > 1 };
        unsigned list_n = s->count + (unsigned)list.has_start;
        if (s->cur >= list_n) s->cur = 0;
        int r = menu_run("POINTS", list_n, s->cur, point_row, &list);
        if (r < 0) { leave(s); return 0; }
        s->cur = (uint8_t)r;
        struct point_detail point = { .lat = s->slat, .lon = s->slon };
        if (r || !list.has_start) {
            unsigned p = point_index(&list, (unsigned)r);
            if (p >= s->count) { trk_msg("<POINT EXPIRED>", 0, 0, 80); continue; }
            point = (struct point_detail){ (unsigned)r + 1u - (unsigned)list.has_start,
                s->p_t[p], trk_point_dist(p), s->p_lat[p], s->p_lon[p] };
        }
        unsigned sel = 0;
        for (;;) {
            int c = menu_run("POINT", 7, sel, point_item, &point);
            if (c < 0) break;
            sel = (unsigned)c;
            if (c == 5 && point.number) {
                s->show = 1;
                s->show_lat = point.lat;
                s->show_lon = point.lon;
                trk_run(".TRK MAP");
                return 0;
            }
            if (c == 6) {
                s->tlat = point.lat;
                s->tlon = point.lon;
                s->have_target = 1;
                trk_run(".TRK RADAR");
                return 0;
            }
        }
    }
}
