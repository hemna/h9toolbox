/* Radio Pool adapted from dkxce/tdh9apps. See ../LICENSE.dkxce.md. */
#include "pl.h"
#include "../sea_fight/link.h"

enum { SNAPSHOT_LENGTH = 2 * MAX_BALLS + 1 };
_Static_assert(SNAPSHOT_LENGTH <= RG_DATA_MAX, "pool snapshot must fit in a radio packet");

static struct rg_link link;
static uint8_t sequence, snapshot[SNAPSHOT_LENGTH], snapshot_sequence;
static uint8_t have_snapshot, send_snapshot;

static void shoot(void)
{
    have_snapshot = 0;
    pl_strike(PL->aim, PL->power);
}

static void rest(void)
{
    pl_pack_sync(snapshot);
    snapshot[SNAPSHOT_LENGTH - 1] = PL->state;
    have_snapshot = send_snapshot = 1;
    snapshot_sequence = sequence++;
    PL->turn = 0;
}

static void retry(void)
{
    if (have_snapshot && !PL->turn) send_snapshot = 1;
}

static void refresh(void)
{
    pl_hud();
    pl_render();
    if (pl_ended()) pl_show_end();
}

static void radio_tick(void)
{
    struct rg_packet packet;
    if (rg_poll(&link, &packet) && packet.kind == 'S' && packet.length == SNAPSHOT_LENGTH &&
        packet.sequence == sequence && !PL->turn && !send_snapshot && PL->state == ST_AIM &&
        pl_apply_sync(packet.data, packet.data[SNAPSHOT_LENGTH - 1])) {
        if (!link.bound) rg_bind(&link, &packet);
        ++sequence;
        PL->turn = 1;
        have_snapshot = 0;
        refresh();
    }
    if (!send_snapshot) return;
    int sent = rg_send(&link, 'S', snapshot_sequence, snapshot, sizeof snapshot);
    if (sent == RG_THROTTLED) return;
    send_snapshot = 0;
    refresh();
    if (sent != RG_SENT) gfx_text(4, 116, "TX ERROR: # RETRIES", 19, 1, GFX_RED, GFX_BLACK);
}

unsigned module_main(const struct h9_api *api, unsigned self)
{
    (void)api;
    (void)self;
    PL->klast = PL->kseen = (uint8_t)h9_key();
    if (!rg_open(&link, 'P', pl_key)) return 0;
    PL->aprs = 1;
    PL->room[0] = (char)('0' + link.room / 10);
    PL->room[1] = (char)('0' + link.room % 10);
    PL->turn = link.role == RG_HOST;
    pl_reset();
    pl_play(shoot, radio_tick, rest, retry);
    rg_close(&link);
    return 0;
}
