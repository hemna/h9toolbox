/* Game adapted from dkxce/tdh9apps. See ../LICENSE.dkxce.md. */
#include "sf.h"

unsigned module_main(const struct h9_api *api, unsigned self)
{
    (void)api;
    (void)self;
    gfx_fill(0, 0, H9_WIDTH, H9_HEIGHT, GFX_BLACK);
    gfx_text(15, 12, "SEA FIGHT", 9, 2, 0x07FF, GFX_BLACK);
    gfx_text(14, 49, "1: PLAY VS CPU", 16, 1, GFX_WHITE, GFX_BLACK);
    gfx_text(14, 68, "2: RADIO LINK", 14, 1, GFX_WHITE, GFX_BLACK);
    gfx_text(14, 106, "BACK: EXIT", 10, 1, GFX_GREY, GFX_BLACK);
    SF->klast = SF->kseen = (uint8_t)h9_key();
    for (;;) {
        unsigned key = sf_key();
        if (key == KEY_BACK) return 0;
        if (key == KEY_1 || key == KEY_MENU) break;
        if (key == KEY_2) {
            const char name[H9_NAME_BYTES] = ".SF RADIO";
            for (unsigned i = 0; i < sizeof name; ++i) H9_REQUEST->name[i] = name[i];
            H9_REQUEST->magic = H9_REQUEST_MAGIC;
            return 0;
        }
        h9_delay(10);
    }
    sf_init();
    sf_board();
    sf_status("YOUR SHOT", COL_CUR);
    sf_play(sf_cpu_fire, 0);
    return 0;
}
