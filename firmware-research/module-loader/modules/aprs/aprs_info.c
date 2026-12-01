/* .APRS INFO: details of the station selected in the list (module
 * ".APRS INFO"; the leading dot hides it from the module menu). Menu: send
 * this station a message (APRS SEND), Back: list, 1-5 or hold Menu: other
 * screens. */
#include "aprs_core.h"
#ifdef H9_TRACKER_NAV
#include "aprs_nav.h"
#endif

static unsigned put_coord(char *out, int32_t v, unsigned deg_digits, char pos, char neg)
{
    unsigned a = (unsigned)(v < 0 ? -v : v), deg = a / 6000, rest = a % 6000, n = 0;
    if (deg_digits == 3) out[n++] = (char)('0' + deg / 100);
    out[n++] = (char)('0' + deg / 10 % 10); out[n++] = (char)('0' + deg % 10);
    out[n++] = (char)('0' + rest / 1000); out[n++] = (char)('0' + rest / 100 % 10); out[n++] = '.';
    out[n++] = (char)('0' + rest / 10 % 10); out[n++] = (char)('0' + rest % 10);
    out[n++] = v < 0 ? neg : pos;
    out[n] = 0;
    return n;
}

static void draw_detail(void)
{
    const struct station *s = &A->st[A->list_sel];
    char b[28];
    unsigned y = BODY_Y + 2;
    aprs_title(s->call);
    gfx_fill(0, TITLE_H, H9_WIDTH, FOOT_Y - TITLE_H, UI_BG);
    if (s->has_pos) {
        unsigned n = put_coord(b, s->lat, 2, 'N', 'S');
        b[n++] = ' ';
        put_coord(b + n, s->lon, 3, 'E', 'W');
        aprs_line(y, b, UI_TEXT, UI_BG); y += 11;
        put_range(b, s);
        aprs_line(y, b, UI_OK, UI_BG); y += 11;
    } else {
        aprs_line(y, "NO POSITION", UI_DIM, UI_BG); y += 11;
    }
    if (s->live) {
        unsigned n = put_str(b, "HEARD ");
        n += put_age(b + n, s);
        if (b[n - 1] != 'W') put_str(b + n, " AGO");
        aprs_line(y, b, UI_DIM, UI_BG);
    } else {
        aprs_line(y, "FROM STOCK BEACON LIST", UI_DIM, UI_BG);
    }
    y += 13;
    aprs_wrap(y, s->text, FOOT_Y - 2, UI_TEXT);
#ifdef H9_TRACKER_NAV
    if (s->has_pos) { aprs_line(FOOT_Y, "MENU SEND BACK LIST 6 NAV", UI_HINT, UI_BG); return; }
#endif
    aprs_line(FOOT_Y, "MENU SEND  BACK LIST  1-5", UI_HINT, UI_BG);
}

unsigned module_main(const struct h9_api *api, unsigned self)
{
    (void)self;
    aprs_open();
    for (;;) {
        unsigned ev = aprs_event();
        if (ev == EV_STORE) { if (aprs_store(api, MAIL_PAGE_INFO)) return 0; }
        else if (ev == EV_REDRAW) {
            if (A->list_sel < A->count) draw_detail();
            else { aprs_go(api, APRS_LIST); return 0; }
        }
#ifdef H9_TRACKER_NAV
        else if (ev == EV_DIGIT + 6 && aprs_navigate(api, A->list_sel, NAV_APRS_INFO)) return 0;
#endif
        else if (aprs_tab(api, ev, TAB_NONE)) return 0;
        else if (ev == EV_HOLD) { if (aprs_go(api, APRS_MAP) || aprs_go(api, APRS_MSG)) return 0; }
        else if (ev == EV_MENU) {
            A->send_sel = 1;                        /* first message to this station */
            put_str(A->draft_to, A->st[A->list_sel].call);
            A->draft_msg[0] = 0;
            A->draft_valid = 1;
            if (aprs_go(api, APRS_SEND)) return 0;
            aprs_line(FOOT_Y, "SEND NOT INSTALLED", UI_DANGER, UI_BG);
        }
        else if (ev == EV_BACK) { aprs_go(api, APRS_LIST); return 0; }
    }
}
