#include <assert.h>
#include <string.h>
#include "trk.h"

static struct trk state;
static struct h9_request mailbox;
static uint32_t ticks;
#undef TRK
#undef TICK
#undef H9_REQUEST
#define TRK (&state)
#define TICK ticks
#define H9_REQUEST (&mailbox)
#define GPS_TZ 13u /* UTC+1 */
#include "trk_core.c"
#include "trk_track.c"
#define module_main open_points
#include "points.c"
#undef module_main
#define module_main open_tracker
#include "tracker.c"
#undef module_main
#define module_main open_map
#include "map.c"
#undef module_main

static int choice, selected_row;
static unsigned list_updates, detail_updates;
static char clock_row[24];

unsigned h9_key(void) { return H9_KEY_NONE; }
void trk_msg(const char *title, const char *a, const char *b, unsigned t)
{
    (void)title; (void)a; (void)b; (void)t;
}

static void record_fix(void)
{
    ticks += state.step_time * 100u;
    state.lon += 10000;
    trk_track_add(&state);
}

int menu_run(const char *title, unsigned count, unsigned sel, menu_label_fn label, void *ctx)
{
    (void)count; (void)sel;
    if (!strcmp(title, "POINTS")) {
        char row[24];
        label((unsigned)selected_row, row, ctx);
        for (unsigned i = 0; i < list_updates; ++i) record_fix();
        return selected_row;
    }
    if (!strcmp(title, "POINT")) {
        for (unsigned i = 0; i < detail_updates; ++i) record_fix();
        label(3, clock_row, ctx);
    }
    return choice;
}

static void test_points(int action)
{
    state = (struct trk){ .magic = TRK_MAGIC, .start_utc = 86395, .cap = 40, .step_time = 60, .step_mode = STEP_TIME };
    ticks = 0;
    for (unsigned i = 0; i < state.cap; ++i) record_fix();
    int32_t selected_lon = state.p_lon[5];
    selected_row = 6;
    choice = action;
    list_updates = 1;    /* the row moves before the user opens it */
    detail_updates = 40; /* the selected point drops out while details are open */
    open_points(0, 0);
    assert(state.dropped == 41 && !strcmp(clock_row, "TIME 01:05:55"));
    if (choice == 6) assert(state.have_target && state.tlon == selected_lon && !strcmp(mailbox.name, ".TRK RADAR"));
    else assert(state.show && state.show_lon == selected_lon && !strcmp(mailbox.name, ".TRK MAP"));

    selected_row = 0;
    choice = 6;
    open_points(0, 0);
    assert(state.tlon == state.slon && !strcmp(clock_row, "TIME 00:59:55"));
    state.start_utc = -1;
    assert(trk_point_clock(0) == -1);
}

static void test_navigation(void)
{
    unsigned brg = 999;
    assert(!nav_range(0, 180000000, 0, -180000000, &brg) && !brg);
    assert(!nav_range(90000000, 20000000, 90000000, -20000000, &brg));
    uint32_t m = nav_range(89900000, 0, 89900000, 1000000, &brg);
    assert(m >= 192 && m <= 196 && brg >= 89 && brg <= 90);
    m = nav_range(60000000, 0, 60000000, 90000000, &brg);
    assert(m >= 4604530 && m <= 4604550 && brg == 49);
    m = nav_range(0, 179999000, 0, -179999000, &brg);
    assert(m >= 220 && m <= 225 && brg == 90);
    m = nav_range(0, 0, 0, 180000000, 0);
    assert(m >= 20015080 && m <= 20015090);
}

static void test_long_track(void)
{
    state = (struct trk){ .cap = MAX_PTS, .start_utc = 0, .step_time = 60, .step_mode = STEP_TIME };
    ticks = 140000u * 100u;
    trk_track_add(&state);
    ++ticks;
    trk_track_add(&state);
    assert(state.count == 1 && state.p_t[0] == 140000);
    ticks += 6000;
    trk_track_add(&state);
    assert(state.count == 2 && state.p_t[1] == 140060);
    state.time_tick = UINT32_MAX - 100;
    ticks = state.time_tick + 6000u;
    trk_track_add(&state);
    assert(state.count == 3 && state.p_t[2] == 140120);
}

static uint8_t bundle[H9_BUNDLE_HEADER + 2 * H9_BUNDLE_ENTRY];
static void read_bundle(void *out, uint32_t address, uint32_t size)
{
    assert(address + size <= sizeof bundle);
    memcpy(out, bundle + address, size);
}

static void test_return_route(unsigned source, const char *page)
{
    struct h9_api api = { .read = read_bundle };
    bundle[10] = 2;
    memcpy(bundle + H9_BUNDLE_HEADER + H9_BUNDLE_ENTRY, TRACKSVR_MODULE, sizeof TRACKSVR_MODULE);
    trk_run(TRACKER_MODULE);
    nav_target_send(mailbox.name, 100, 200, source);
    open_tracker(&api, 0);
    assert(!strcmp(mailbox.name, ".TRK RADAR"));
    choice = 7;
    open_tracker(&api, 0);
    assert(!strcmp(mailbox.name, TRACKSVR_MODULE) && mailbox.name[sizeof TRACKSVR_MODULE] == WAYPOINTS_RETURN_TAG);
    trk_run(TRACKER_MODULE);
    nav_target_send_waypoint(mailbox.name, 300, 400, 1);
    open_tracker(&api, 0);
    choice = MENU_BACK;
    open_tracker(&api, 0);
    assert(!strcmp(mailbox.name, TRACKSVR_MODULE) && mailbox.name[sizeof TRACKSVR_MODULE] == WAYPOINTS_RETURN_TAG);
    trk_run(TRACKER_MODULE); /* Back in Tracker Saver */
    open_tracker(&api, 0);
    assert(!strcmp(mailbox.name, page));

    trk_run(TRACKER_MODULE);
    nav_target_send_waypoint(mailbox.name, 300, 400, 0); /* direct launch from Toolbox */
    open_tracker(&api, 0);
    open_tracker(&api, 0);
    assert(!strcmp(mailbox.name, TRACKSVR_MODULE) && !mailbox.name[sizeof TRACKSVR_MODULE]);
}

int main(void)
{
    test_navigation();
    test_long_track();
    test_points(5);
    test_points(6);
    test_return_route(NAV_APRS_INFO, ".APRS INFO");
    test_return_route(NAV_APRS_MAP, "APRS MAP");
    for (unsigned i = 0; i < 13; ++i) { pan_key(&state, KEY_4); pan_key(&state, KEY_8); }
    assert(state.pan_x == 130 && state.pan_y == -130);
    for (unsigned i = 0; i < 4000; ++i) { pan_key(&state, KEY_4); pan_key(&state, KEY_8); }
    assert(state.pan_x == 32760 && state.pan_y == -32760);
    return 0;
}
