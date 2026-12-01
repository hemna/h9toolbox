/* Game adapted from dkxce/tdh9apps. See ../LICENSE.dkxce.md. */
#include "pl.h"

static void local_shot(void)
{
    pl_strike(PL->aim, PL->power);
}

unsigned module_main(const struct h9_api *api, unsigned self)
{
    (void)api;
    (void)self;
    gfx_fill(0, 0, H9_WIDTH, H9_HEIGHT, GFX_BLACK);
    gfx_text(15, 12, "RADIO POOL", 10, 2, 0x07FF, GFX_BLACK);
    gfx_text(14, 49, "1: PLAY LOCAL", 14, 1, GFX_WHITE, GFX_BLACK);
    gfx_text(14, 68, "2: RADIO LINK", 14, 1, GFX_WHITE, GFX_BLACK);
    gfx_text(14, 106, "BACK: EXIT", 10, 1, GFX_GREY, GFX_BLACK);
    PL->klast = PL->kseen = (uint8_t)h9_key();
    for (;;) {
        unsigned key = pl_key();
        if (key == KEY_BACK) return 0;
        if (key == KEY_1 || key == KEY_MENU) break;
        if (key == KEY_2) {
            const char name[H9_NAME_BYTES] = ".PL RADIO";
            for (unsigned i = 0; i < sizeof name; ++i) H9_REQUEST->name[i] = name[i];
            H9_REQUEST->magic = H9_REQUEST_MAGIC;
            return 0;
        }
        h9_delay(10);
    }
    pl_reset();
    pl_play(local_shot, 0, 0, 0);
    return 0;
}
