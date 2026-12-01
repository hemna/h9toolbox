/* Radio Sea Fight adapted from dkxce/tdh9apps. See ../LICENSE.dkxce.md. */
#include "sf.h"
#include "link.h"

static struct rg_link link;
static uint8_t sequence, reply_sequence, reply[3];
static uint8_t have_reply, queued_reply, reply_sent;

static void fire(void)
{
    struct sf *s = SF;
    uint8_t shot[2] = { (uint8_t)s->cx, (uint8_t)s->cy };
    if (s->pending) { shot[0] = (uint8_t)s->fx; shot[1] = (uint8_t)s->fy; }
    int sent = rg_send(&link, 'F', sequence, shot, sizeof shot);
    if (sent != RG_SENT) {
        sf_status(sent == RG_THROTTLED ? "WAIT BEFORE RETRY" : "CHECK TX ROUTE", GFX_RED);
        return;
    }
    s->fx = s->ox = (int8_t)shot[0];
    s->fy = s->oy = (int8_t)shot[1];
    s->started = s->pending = 1;
    s->timeout = s->turn = 0;
    s->ftick = TICK;
    sf_board();     /* The stock TX screen may have drawn over us. */
    sf_status("SHOT SENT. WAITING", COL_CUR);
}

static void take_fire(const struct rg_packet *packet)
{
    struct sf *s = SF;
    unsigned x = packet->data[0], y = packet->data[1];
    if (x >= N || y >= N) return;
    if (have_reply && packet->sequence == reply_sequence && reply[0] == x && reply[1] == y) {
        queued_reply = 1;
        return;
    }
    if (s->turn || s->pending || queued_reply || !s->myhp || packet->sequence != sequence) return;
    uint8_t *cell = &AT(s->my, x, y);
    if (*cell != C_SHIP && *cell != C_WATER) return;
    if (!link.bound) rg_bind(&link, packet);
    s->started = 1;
    s->lx = (int8_t)x;
    s->ly = (int8_t)y;
    reply[0] = (uint8_t)x;
    reply[1] = (uint8_t)y;
    unsigned hit = *cell == C_SHIP;
    *cell = hit ? C_HIT : C_MISS;
    reply[2] = (uint8_t)hit;
    if (hit) --s->myhp;
    sf_cell(MY_X, x, y, *cell, 2);
    reply_sequence = sequence++;
    have_reply = queued_reply = 1;
    reply_sent = 0;
}

static void take_reply(const struct rg_packet *packet)
{
    struct sf *s = SF;
    unsigned x = packet->data[0], y = packet->data[1], hit = packet->data[2];
    if (!s->pending || packet->sequence != sequence || x != (unsigned)s->fx ||
        y != (unsigned)s->fy || x >= N || y >= N || hit > 1) return;
    if (!link.bound) rg_bind(&link, packet);
    ++sequence;
    s->pending = s->timeout = 0;
    s->turn = (uint8_t)hit;
    AT(s->en, x, y) = hit ? C_HIT : C_MISS;
    if (hit && s->enhp) --s->enhp;
    sf_cell(EN_X, x, y, AT(s->en, x, y), x == (unsigned)s->cx && y == (unsigned)s->cy);
    sf_status(hit ? "HIT. SHOOT AGAIN" : "MISS. WAIT FOR PEER", hit ? COL_CUR : COL_MISS);
}

static void radio_tick(void)
{
    struct rg_packet packet;
    if (rg_poll(&link, &packet)) {
        if (packet.kind == 'F' && packet.length == 2) take_fire(&packet);
        else if (packet.kind == 'R' && packet.length == 3) take_reply(&packet);
    }
    if (!queued_reply) return;
    int sent = rg_send(&link, 'R', reply_sequence, reply, sizeof reply);
    if (sent == RG_THROTTLED) return;
    if (sent != RG_SENT) {
        sf_status("CHECK TX ROUTE", GFX_RED);
        queued_reply = 0;
        return;
    }
    queued_reply = 0;
    if (!reply_sent) {
        SF->turn = !reply[2];
        reply_sent = 1;
    }
    if (SF->myhp && SF->enhp) {
        sf_board();
        sf_status(SF->turn ? "YOUR SHOT" : "WAIT FOR PEER", COL_CUR);
    }
}

unsigned module_main(const struct h9_api *api, unsigned self)
{
    (void)api;
    (void)self;
    SF->klast = SF->kseen = (uint8_t)h9_key();
    if (!rg_open(&link, 'S', sf_key)) return 0;
    SF->aprs = 1;
    SF->room[0] = (char)('0' + link.room / 10);
    SF->room[1] = (char)('0' + link.room % 10);
    sf_init();
    SF->turn = link.role == RG_HOST;
    sf_board();
    sf_status(SF->turn ? "YOUR SHOT" : "WAIT FOR HOST", COL_CUR);
    sf_play(fire, radio_tick);
    rg_close(&link);
    return 0;
}
