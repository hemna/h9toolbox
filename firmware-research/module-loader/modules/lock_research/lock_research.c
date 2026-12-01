/* Keypad diagnostic inspired by dkxce's Lock Research (MIT, ../LICENSE.dkxce.md).
 * Watch the known stock lock byte and decoded keypad rather than scanning
 * arbitrary memory windows while the radio is running. */
#include "app_theme.h"

#ifndef STOCK_KEYPAD_LOCKED
#define STOCK_KEYPAD_LOCKED (*(const volatile uint8_t *)0x11AC2u)
#endif

static void show_byte(unsigned y, unsigned value, unsigned scale)
{
    const char hex[] = "0123456789ABCDEF";
    char number[3] = { hex[(value >> 4) & 15], hex[value & 15], 0 };
    gfx_text(UI_LEFT, y, number, 2, scale, UI_ACCENT, UI_BG);
}

unsigned module_main(const struct h9_api *api, unsigned self)
{
    (void)api;
    (void)self;
    gfx_fill(0, 0, H9_WIDTH, H9_HEIGHT, UI_BG);
    ui_title("LOCK RESEARCH");
    gfx_text(UI_LEFT, 28, "STOCK LOCK FLAG", 25, 1, UI_DIM, UI_BG);
    gfx_text(UI_LEFT, 51, "KEY SCAN CODE", 25, 1, UI_DIM, UI_BG);
    ui_footer("BACK  TOOLBOX");
    gfx_wait_release();
    unsigned prior_key = 256, prior_lock = 256;
    for (;;) {
        unsigned key = h9_key(), locked = STOCK_KEYPAD_LOCKED;
        if (key == H9_KEY_BACK) break;
        if (locked != prior_lock) {
            show_byte(39, locked, 1);
            prior_lock = locked;
        }
        if (key != prior_key) {
            show_byte(65, key, 2);
            prior_key = key;
        }
        h9_delay(25);
    }
    gfx_wait_release();
    return 0;
}
