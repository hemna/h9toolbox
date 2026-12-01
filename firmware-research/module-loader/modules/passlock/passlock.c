/* Foreground PIN lock adapted from dkxce's Passlock (MIT, ../LICENSE.dkxce.md). */
#include "app_theme.h"

enum { PIN_DIGITS = 4 };

static int enter_pin(const char *title, unsigned *pin, int cancel)
{
    unsigned value = 0, digits = 0;
    gfx_fill(0, 0, H9_WIDTH, H9_HEIGHT, UI_BG);
    ui_title(title);
    gfx_text(UI_LEFT, 34, "ENTER FOUR DIGITS", 25, 1, UI_TEXT, UI_BG);
    ui_footer(cancel ? "MENU OK  BACK CANCEL" : "MENU OK  BACK CLEAR");
    for (;;) {
        char masked[PIN_DIGITS + 1];
        for (unsigned i = 0; i < PIN_DIGITS; ++i) masked[i] = i < digits ? '*' : '-';
        masked[PIN_DIGITS] = 0;
        gfx_text(56, 58, masked, PIN_DIGITS, 2, UI_ACCENT, UI_BG);
        unsigned key = gfx_wait_key();
        gfx_wait_release();
        if (key >= 2 && key <= 11 && digits < PIN_DIGITS) {
            value = value * 10 + key - 2;
            ++digits;
        } else if (key == H9_KEY_MENU && digits == PIN_DIGITS) {
            *pin = value;
            return 1;
        } else if (key == H9_KEY_BACK) {
            if (cancel) return 0;
            value = digits = 0;
        }
    }
}

unsigned module_main(const struct h9_api *api, unsigned self)
{
    (void)api;
    (void)self;
    unsigned pin, check;
    gfx_fill(0, 0, H9_WIDTH, H9_HEIGHT, UI_BG);
    ui_title("PASSLOCK");
    gfx_text(UI_LEFT, 31, "LOCK THIS APP SESSION", 26, 1, UI_TEXT, UI_BG);
    gfx_text(UI_LEFT, 49, "RESTART CLEARS THE PIN", 26, 1, UI_DIM, UI_BG);
    ui_footer("MENU SET PIN  BACK EXIT");
    gfx_wait_release();
    unsigned key;
    do { key = gfx_wait_key(); gfx_wait_release(); }
    while (key != H9_KEY_MENU && key != H9_KEY_BACK);
    if (key == H9_KEY_BACK || !enter_pin("SET PIN", &pin, 1) ||
        !enter_pin("CONFIRM PIN", &check, 1)) return 0;
    if (pin != check) {
        ui_footer("PINS DIFFER  PRESS A KEY");
        gfx_wait_key();
        gfx_wait_release();
        return 0;
    }
    while (enter_pin("SESSION LOCKED", &check, 0) && pin != check) {
        ui_footer("INCORRECT PIN");
        h9_delay(800);
    }
    return 0;
}
