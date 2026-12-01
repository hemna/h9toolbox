/* Read-only lock diagnostic adapted from dkxce's Diaglock (MIT, ../LICENSE.dkxce.md). */
#include "app_theme.h"

#ifndef STOCK_KEYPAD_LOCKED
#define STOCK_KEYPAD_LOCKED (*(const volatile uint8_t *)0x11AC2u)
#endif

unsigned module_main(const struct h9_api *api, unsigned self)
{
    (void)api;
    (void)self;
    gfx_fill(0, 0, H9_WIDTH, H9_HEIGHT, UI_BG);
    ui_title("LOCK STATUS");
    gfx_text(UI_LEFT, 32, "STOCK KEYPAD", 24, 1, UI_DIM, UI_BG);
    unsigned state = STOCK_KEYPAD_LOCKED;
    gfx_text(UI_LEFT, 48, state == 1 ? "LOCKED" : state == 0 ? "UNLOCKED" : "UNKNOWN", 24, 1, UI_TEXT, UI_BG);
    gfx_text(UI_LEFT, 73, "HOLD * ON THE RADIO", 26, 1, UI_HINT, UI_BG);
    gfx_text(UI_LEFT, 87, "SCREEN TO TOGGLE", 26, 1, UI_HINT, UI_BG);
    ui_footer("BACK  TOOLBOX");
    gfx_wait_release();
    while (gfx_wait_key() != H9_KEY_BACK) gfx_wait_release();
    gfx_wait_release();
    return 0;
}
