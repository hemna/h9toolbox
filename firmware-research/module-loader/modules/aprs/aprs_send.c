/* APRS SEND (module "APRS SEND": in the module menu, by holding Menu on
 * APRS MSG, or with Menu on a station's details):
 * send one packet from your callsign through stock's own KISS transmit
 * routine 0x01E5DBCC, which keys, sends, waits the airtime and unkeys with
 * stock's own checks (resource-flash-log.md 2026-11-10). H9 Toolbox never
 * drives the transmitter itself.
 * Items: TO (recipient, typed; starts as the station selected in the list),
 * MSG (typed), REVIEW SEND, a STATUS test, and QUICK texts that fill MSG.
 * Up/Down choose; Menu: edit TO/MSG, or review, then Menu again: transmit;
 * Back: cancel / list; hold Menu: station list.
 * Typing (aprs_edit.c): digits multi-tap (2 = ABC2 … 0 = space 0,
 * 1 = .,?!-/@1), Back deletes, Menu or Up/Down finish. The shared APRS state
 * keeps the draft when switching screens, until the radio reboots.
 * Review switches to the APRS TX CH side (Lock and Auto alike; A+B keeps the
 * current side); leaving review returns to the APRS RX CH side. */
#include "aprs_core.h"
#include "aprs_edit.h"
#include "aprs_tx.h"
#include "../../menu-replacement/channel_labels.h"

#ifndef APRS_STOCK_BYTE
#define APRS_STOCK_BYTE(address) (*(const volatile uint8_t *)(uintptr_t)(address))
#define APRS_STOCK_WORD(address) (*(const volatile uint32_t *)(uintptr_t)(address))
#define APRS_NOR_READY (*(const volatile uint16_t *)0x12234u == 0x5AA5u)
#define APRS_DECODE_VFO(bytes) ((uint32_t (*)(const void *))0x01E56008u)(bytes)
#endif

int radio_partition_read(unsigned partition, unsigned offset, void *dst, unsigned length);

#ifndef APRS_WORKING_TX
/* Use the same frequency calculation as stock TX prepare. These working
 * values are populated by stock for the selected side during RF setup. */
#define APRS_RX_WORD (*(const volatile uint32_t *)0x11C8Cu)
#define APRS_TX_FROM_RX (*(const volatile uint8_t *)0x12BBAu)
#define APRS_SHIFT_MODE (*(const volatile uint8_t *)0x12259u)
#define APRS_WORKING_TX() (((uint32_t (*)(uint32_t, unsigned))0x01E56AE2u)( \
    APRS_TX_FROM_RX ? APRS_RX_WORD : TX_FREQ, APRS_SHIFT_MODE))
#endif

static const char STATUS[] = "H9 Toolbox test";
static const char *const QUICK[] = { "QSL 73", "TEST, PLEASE ACK" };
enum { I_TO, I_MSG, I_SEND, I_STATUS, I_QUICK, ITEMS = I_QUICK + 2 };
enum { LIST_Y = BODY_Y + 22, ROW_H = 12, SHOW = 25, ADDRESSEE = 9 };
enum { CHOOSE, EDIT, REVIEW, DONE };
enum { TX_CELLS = 26, TX_ROW = BODY_Y + 10, SCROLL_POLL = 10 };

struct send_route {
    uint32_t frequency;
    uint8_t side, setting;
};

struct tx_display {
    const struct h9_api *api;
    uint32_t start;
    unsigned length, offset;
    char text[3 + CHANNEL_LABELS_MAX + 3 + 10 + sizeof " MHz"];
};

static uint32_t live_tx_frequency(unsigned side)
{
    return aprs_route_on_side(side) ? APRS_WORKING_TX() : 0;
}

static void select_route(struct send_route *route)
{
    route->setting = (uint8_t)aprs_tx_setting();
    /* Stock KISS takes PTT from the logical side even during Dual Watch. */
    route->side = route->setting < 4 ? route->setting & 1u : aprs_logical_side();
    route->frequency = 0;
}

static void prepare_route(struct send_route *route)
{
    select_route(route);
    if (route->setting > 4) return;
    aprs_side(route->side);
    route->frequency = live_tx_frequency(route->side);
}

static int route_matches(const struct send_route *route)
{
    return aprs_tx_setting() == route->setting && live_tx_frequency(route->side) == route->frequency;
}

static unsigned tx_memory(unsigned side)
{
    if (!APRS_STOCK_BYTE(0x11AE9u + side) || APRS_STOCK_BYTE(0x12BB2u + side) != 1) return 0;
    unsigned channel = APRS_STOCK_BYTE(0x11AEFu + side);
    return channel <= CHANNEL_LABELS_COUNT ? channel : 0;
}

static uint32_t preview_frequency(unsigned side)
{
    if (aprs_route_on_side(side)) return APRS_WORKING_TX();
    uint32_t rx = APRS_STOCK_WORD(0x11CA0u + 8 * side);
    uint32_t tx = APRS_STOCK_WORD(0x11CA4u + 8 * side);
    if (!rx || !tx) return 0;
    unsigned reverse = APRS_STOCK_BYTE(0x11AEDu) != 0;
    unsigned talk = APRS_STOCK_BYTE(0x12BBAu) != 0;
    /* Normal memories have separate RX/TX words and stock sets offset to zero. */
    if (APRS_STOCK_BYTE(0x11AE9u + side)) return tx_memory(side) ? (reverse ^ talk ? rx : tx) : 0;
    if (rx != tx) return 0;
    uint32_t data;
    if (radio_partition_read(4, 0x195Eu + 16 * side, &data, 1)) return 0;
    unsigned direction = *(const uint8_t *)&data & 3u;
    if (direction == 0) return tx;
    if (direction > 2 || radio_partition_read(4, 0xCB0u + 4 * side, &data, 4)) return 0;
    uint32_t offset = APRS_DECODE_VFO(&data);
    if (!offset) return tx;
    if (reverse || talk || APRS_STOCK_BYTE(0x11AEBu) || APRS_STOCK_BYTE(0x12B9Du)) return 0;
    uint32_t low = APRS_STOCK_WORD(0xC120u), high = APRS_STOCK_WORD(0xC124u);
    if (tx < low || tx > high) return 0;
    uint32_t shifted = direction == 1 ? tx - offset : tx + offset;
    return shifted >= low && shifted <= high ? shifted : 0;
}

static int read_labels(void *context, uint32_t address, void *dst, unsigned length)
{
    const struct h9_api *api = context;
    if (!APRS_NOR_READY) return 0;
    api->read(dst, address, length);
    return 1;
}

static void tx_name(struct tx_display *display, unsigned side, char *name)
{
    unsigned channel = tx_memory(side);
    if (!channel) {
        unsigned n = put_str(name, APRS_STOCK_BYTE(0x11AE9u + side) ? "CH " : "VFO ");
        name[n] = (char)('A' + side);
        name[n + 1] = 0;
        return;
    }
    const struct channel_labels_io io = { .ctx = (void *)display->api, .read = read_labels };
    channel_label_display_name(&io, channel, name);
    if (name[0]) return;

    uint32_t words[2];
    const unsigned char *raw = (const unsigned char *)words;
    unsigned n = 0;
    if (!radio_partition_read(4, 0xD40u + (channel - 1) * 8, words, sizeof words)) {
        while (n < sizeof words && raw[n] >= ' ' && raw[n] <= '~') {
            name[n] = (char)raw[n];
            ++n;
        }
        while (n && name[n - 1] == ' ') --n;
    }
    name[n] = 0;
    if (!n) put_uint(name + put_str(name, "CH "), channel);
}

static void set_tx_display(struct tx_display *display, const struct send_route *route)
{
    char *text = display->text;
    unsigned n = put_str(text, "TX ");
    if (route->setting <= 4) {
        tx_name(display, route->side, text + n);
        while (text[n]) ++n;
    } else n += put_str(text + n, "UNAVAILABLE");
    n += put_str(text + n, " - ");
    n += route->frequency ? aprs_tx_mhz(text + n, route->frequency) : put_str(text + n, "--");
    display->length = n + put_str(text + n, " MHz");
    display->start = TICK;
    display->offset = 0;
}

static unsigned tx_scroll_offset(unsigned length, uint32_t elapsed)
{
    enum { PAUSE = 100, STEP = 23 };    /* match the main screen's channel-name scroll */
    if (length <= TX_CELLS) return 0;
    unsigned last = length - TX_CELLS;
    unsigned phase = elapsed % (2 * PAUSE + STEP * (last - 1));
    if (phase < PAUSE) return 0;
    unsigned first = 1 + (phase - PAUSE) / STEP;
    return first < last ? first : last;
}

static void draw_tx(const struct tx_display *display)
{
    aprs_line(TX_ROW, display->text + display->offset, UI_TEXT, UI_BG);
}

static void save_draft(const struct edit *to, const struct edit *msg)
{
    put_str(A->draft_to, to->buf);
    put_str(A->draft_msg, msg->buf);
    A->draft_valid = 1;
}

/* Info field for item i into out; returns why it cannot be sent, or 0. */
static const char *info_of(unsigned i, char *out, const struct edit *to, const struct edit *msg)
{
    if (i == I_STATUS) { out[0] = '>'; put_str(out + 1, STATUS); return 0; }
    if (!to->len) return "ENTER A STATION (TO)";
    if (!msg->len) return "ENTER A MESSAGE (MSG)";
    unsigned n = 0, k = 0;
    out[n++] = ':';
    for (; k < ADDRESSEE && to->buf[k]; k++) out[n++] = to->buf[k];
    for (; k < ADDRESSEE; k++) out[n++] = ' ';
    out[n++] = ':';
    n += put_str(out + n, msg->buf);
    out[n++] = '{';
    put_uint(out + n, A->msg_id % 99 + 1);
    return 0;
}

/* A sent message at the top of the MSG list (from you, white, not "new").
 * Heard back through a digipeater it is not listed twice: the receive side
 * skips a message with the same sender and text. */
static void sent(const char *to, const char *text, unsigned id)
{
    for (unsigned i = MESSAGES - 1; i > 0; i--) A->msg[i] = A->msg[i - 1];
    if (A->msgs < MESSAGES) A->msgs++;
    struct message *m = &A->msg[0];
    unsigned n = 0;
    for (; n < CALL - 1 && A->mycall[n]; n++) m->from[n] = A->mycall[n];
    m->from[n] = 0;
    for (n = 0; n < CALL - 1 && to[n]; n++) m->to[n] = to[n];
    m->to[n] = 0;
    for (n = 0; n < MSG_TEXT - 1 && text[n]; n++) m->text[n] = text[n];
    m->text[n] = 0;
    m->live = 1;
    m->mine = 0;
    m->acked = 0;
    m->rejected = 0;
    m->id = (uint8_t)id;                    /* the other station's ack carries it */
    A->msg_sel = 0;
    A->mail_dirty = 1;
}

static const char *problem(unsigned i, char *info, uint8_t *kiss, unsigned *len,
                           const struct edit *to, const struct edit *msg, const struct send_route *route)
{
    const char *why = info_of(i, info, to, msg);
    if (why) return why;
    if (!A->mycall[0]) return "NO CALLSIGN SET";
    if (route->setting > 4) return "CHECK APRS TX SETTING";
    if (!route->frequency) return "APRS TX ROUTE UNREADY";
    *len = aprs_tx_kiss(kiss, A->mycall, APRS_TX_DEST, APRS_TX_PATH, info);
    return *len ? 0 : "BAD CALLSIGN";
}

static void header(const struct tx_display *display)
{
    char b[28];
    aprs_title("APRS SEND");
    gfx_fill(0, TITLE_H, H9_WIDTH, FOOT_Y - TITLE_H, UI_BG);
    unsigned n = put_str(b, "FROM ");
    put_str(b + n, A->mycall[0] ? A->mycall : "?");
    aprs_line(BODY_Y, b, UI_OK, UI_BG);
    draw_tx(display);
}

/* Row i: label and value; while editing, the value's tail and a cursor. */
static void draw_row(unsigned i, int editing, const struct edit *to, const struct edit *msg)
{
    static const char *const LABEL[ITEMS] = { "TO ", "MSG ", "REVIEW SEND", "STATUS ", "QUICK ", "QUICK " };
    char b[32];
    unsigned y = LIST_Y + i * ROW_H;
    int sel = i == A->send_sel;
    uint16_t bg = editing ? UI_EDIT : sel ? UI_ACCENT : UI_BG;
    unsigned n = put_str(b, LABEL[i]);
    const char *v = i == I_TO ? to->buf : i == I_MSG ? msg->buf : i == I_STATUS ? STATUS
                  : i >= I_QUICK ? QUICK[i - I_QUICK] : "";
    unsigned vlen = 0;
    while (v[vlen]) vlen++;
    unsigned room = SHOW - n;                       /* the end of a long value stays visible */
    if (vlen > room) v += vlen - room;
    n += put_str(b + n, v);
    if (editing) b[n++] = '_', b[n] = 0;
    else if ((i == I_TO || i == I_MSG) && !vlen) put_str(b + n, "-");
    gfx_fill(0, y, H9_WIDTH, ROW_H, bg);
    gfx_text(4, y + 2, b, 25, 1, sel || editing ? UI_BG : UI_TEXT, bg);
}

static void draw_choose(int editing, const struct edit *to, const struct edit *msg, const struct tx_display *display)
{
    header(display);
    for (unsigned i = 0; i < ITEMS; i++) draw_row(i, editing && i == A->send_sel, to, msg);
    aprs_line(FOOT_Y, editing ? "0-9 TYPE BACK DEL MENU OK" : "MENU PICK  BACK LIST", UI_HINT, UI_BG);
}

static void draw_review(const char *why, const char *info, const struct tx_display *display)
{
    header(display);
    aprs_line(BODY_Y + 20, "TO " APRS_TX_DEST " VIA " APRS_TX_PATH, UI_DIM, UI_BG);
    aprs_wrap(BODY_Y + 34, info, FOOT_Y - 14, UI_TEXT);
    if (why) {
        aprs_line(FOOT_Y - 12, why, UI_DANGER, UI_BG);
        aprs_line(FOOT_Y, "BACK CHANGE", UI_HINT, UI_BG);
    } else {
        aprs_line(FOOT_Y, "MENU TRANSMIT  BACK CANCEL", UI_ACCENT, UI_BG);
    }
}

static void preview_tx(struct tx_display *display)
{
    struct send_route route;
    select_route(&route);
    if (route.setting <= 4) route.frequency = preview_frequency(route.side);
    set_tx_display(display, &route);
}

unsigned module_main(const struct h9_api *api, unsigned self)
{
    char info[APRS_TX_INFO_MAX + 1];
    uint8_t kiss[APRS_TX_KISS_MAX];
    struct edit to, msg;
    struct send_route tx = {0};
    struct tx_display display = { .api = api };
    unsigned state = CHOOSE, len = 0;
    const char *why = 0;
    (void)self;
    unsigned route = H9_HAS_MESSAGES ? H9_MSG_ROUTE : 0;
    aprs_open();
    preview_tx(&display);
    edit_init(&to, ADDRESSEE, 1, A->draft_valid ? A->draft_to :
              !route && A->count && A->list_sel < A->count ? A->st[A->list_sel].call : 0);
    edit_init(&msg, EDIT_MAX, 0, A->draft_valid ? A->draft_msg : 0);
    if (!A->draft_valid && to.len) A->send_sel = I_MSG;
    if (A->send_sel >= ITEMS) A->send_sel = I_TO;
    for (;;) {
        uint32_t deadline = TICK + SCROLL_POLL;
        unsigned ev = aprs_event_until(display.length > TX_CELLS ? &deadline : 0);
        if (ev == EV_IDLE) {
            unsigned offset = tx_scroll_offset(display.length, TICK - display.start);
            if (offset != display.offset) {
                display.offset = offset;
                draw_tx(&display);
            }
            continue;
        }
        if (ev == EV_STORE) {
            if (state != DONE) save_draft(&to, &msg);
            if (aprs_store(api, state == DONE ? MAIL_PAGE_MSG : MAIL_PAGE_SEND)) return 0;
            continue;
        }
        if (ev == EV_HOLD) {
            if (route) { aprs_close(); return 0; }
            if (aprs_go(api, APRS_LIST)) return 0;
            continue;
        }
        if (ev == EV_REDRAW) {
            if (state == REVIEW) draw_review(why, info, &display);
            else if (state != DONE) draw_choose(state == EDIT, &to, &msg, &display);
            continue;
        }
        if (state == EDIT) {
            struct edit *e = A->send_sel == I_TO ? &to : &msg;
            if (ev >= EV_DIGIT && ev <= EV_DIGIT + 9) edit_digit(e, ev - EV_DIGIT, TICK);
            else if (ev == EV_BACK) edit_back(e);
            else {                                  /* Menu, Up or Down: done */
                state = CHOOSE;
                if (ev == EV_MENU) A->send_sel = A->send_sel == I_TO ? I_MSG : I_SEND;
                else if (ev == EV_UP) A->send_sel = A->send_sel ? A->send_sel - 1 : ITEMS - 1;
                else if (ev == EV_DOWN) A->send_sel = A->send_sel + 1 < ITEMS ? A->send_sel + 1 : 0;
            }
            save_draft(&to, &msg);
            A->dirty = 1;
            continue;
        }
        if (state == REVIEW && ev == EV_MENU && !why) {
            header(&display);
            aprs_line(BODY_Y + 40, "REQUESTING TX...", UI_DANGER, UI_BG);
            if (!route_matches(&tx)) {
                why = "TX ROUTE CHANGED";
                A->dirty = 1;
                continue;
            }
            ((void (*)(const uint8_t *, unsigned))STOCK_KISS_TX)(kiss, len);
            aprs_quiet();                           /* stock's end of TX turns the speaker on */
            if (A->send_sel == I_SEND) {
                unsigned id = A->msg_id % 99 + 1;   /* the {id that info_of put in the packet */
                A->msg_id++;
                sent(to.buf, msg.buf, id);
                edit_init(&msg, EDIT_MAX, 0, 0);    /* sent: start the next one empty */
                A->draft_valid = 0;                 /* a new Send follows the current station */
                A->send_sel = I_MSG;
            }
            header(&display);                       /* stock may have drawn over us */
            aprs_line(BODY_Y + 30, "TX REQUESTED", UI_OK, UI_BG);
            aprs_wrap(BODY_Y + 44, info, FOOT_Y - 2, UI_TEXT);
            aprs_line(FOOT_Y, "ANY KEY BACK", UI_HINT, UI_BG);
            A->last_key = h9_key();
            state = DONE;
            continue;
        }
        if (state != CHOOSE) {                      /* review or result: back to the items */
            if (ev == EV_BACK || ev == EV_MENU || state == DONE) {
                aprs_side(aprs_rx_side());          /* back to the APRS RX channel */
                preview_tx(&display);
                state = CHOOSE;
                A->dirty = 1;
            }
            continue;
        }
        if (ev == EV_BACK) {
            if (route == H9_MSG_INBOX || route == H9_MSG_SENT) aprs_go(api, APRS_MSG);
            else if (route) aprs_close();
            else aprs_go(api, APRS_LIST);
            return 0;
        }
        else if (ev == EV_UP) { A->send_sel = A->send_sel ? A->send_sel - 1 : ITEMS - 1; A->dirty = 1; }
        else if (ev == EV_DOWN) { A->send_sel = A->send_sel + 1 < ITEMS ? A->send_sel + 1 : 0; A->dirty = 1; }
        else if (ev == EV_MENU) {
            unsigned i = A->send_sel;
            if (i == I_TO || i == I_MSG) {
                state = EDIT;
            } else if (i >= I_QUICK) {
                edit_init(&msg, EDIT_MAX, 0, QUICK[i - I_QUICK]);
                save_draft(&to, &msg);
                A->send_sel = I_SEND;
            } else {
                prepare_route(&tx);
                set_tx_display(&display, &tx);
                info[0] = 0;
                why = problem(i, info, kiss, &len, &to, &msg, &tx);
                state = REVIEW;
            }
            A->dirty = 1;
        } else if (ev >= EV_DIGIT && ev <= EV_DIGIT + 9 && (A->send_sel == I_TO || A->send_sel == I_MSG)) {
            /* Typing on TO or MSG starts editing it, replacing TO's default. */
            struct edit *e = A->send_sel == I_TO ? &to : &msg;
            if (e == &to) edit_init(&to, ADDRESSEE, 1, 0);
            edit_digit(e, ev - EV_DIGIT, TICK);
            save_draft(&to, &msg);
            state = EDIT;
            A->dirty = 1;
        }
    }
}
