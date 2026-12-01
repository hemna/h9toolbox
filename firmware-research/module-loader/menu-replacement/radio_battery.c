#include "radio_battery.h"
#include "app_theme.h"

#ifndef RADIO_BATTERY_CENTIVOLTS
#define RADIO_BATTERY_CENTIVOLTS (*(const volatile uint16_t *)0x11b80u)
#endif

unsigned radio_battery_percent(unsigned centivolts)
{
    /* Two series cells. Values are pack centivolts at 10% intervals. */
    static const uint16_t points[] = { 670, 720, 736, 744, 752, 760, 770, 784, 798, 812, 824 };
    if (centivolts <= points[0]) return 0;
    for (unsigned i = 1; i < sizeof points / sizeof points[0]; ++i) {
        if (centivolts < points[i]) {
            unsigned low = points[i - 1];
            return 10 * (i - 1) + 10 * (centivolts - low) / (points[i] - low);
        }
    }
    return 100;
}

enum { GLYPH_WIDTH = 3, GLYPH_HEIGHT = 5, GLYPH_STEP = 4, PERCENT = 10 };

#define GLYPH(a, b, c, d, e) ((a) | (b) << 3 | (c) << 6 | (d) << 9 | (e) << 12)
static const uint16_t glyphs[] = {
    GLYPH(7, 5, 5, 5, 7), GLYPH(2, 6, 2, 2, 7), GLYPH(7, 1, 7, 4, 7),
    GLYPH(7, 1, 7, 1, 7), GLYPH(5, 5, 7, 1, 1), GLYPH(7, 4, 7, 1, 7),
    GLYPH(7, 4, 7, 5, 7), GLYPH(7, 1, 2, 2, 2), GLYPH(7, 5, 7, 5, 7),
    GLYPH(7, 5, 7, 1, 7), GLYPH(5, 1, 2, 4, 5),
};
#undef GLYPH

int radio_battery_draw(unsigned x, unsigned y, unsigned width, unsigned height)
{
    unsigned voltage = RADIO_BATTERY_CENTIVOLTS;
    if (!voltage || !x || x >= H9_WIDTH || width >= H9_WIDTH - x || width < 13 ||
        y >= H9_HEIGHT || height >= H9_HEIGHT - y || height < GLYPH_HEIGHT - 1) return 0;

    unsigned percent = radio_battery_percent(voltage);
    uint8_t digits[4];
    unsigned count = 0;
    if (percent == 100) digits[count++] = 1;
    if (percent >= 10) digits[count++] = (percent / 10) % 10;
    digits[count++] = percent % 10;
    digits[count++] = PERCENT;

    unsigned text_width = count * GLYPH_STEP - 1;
    unsigned left = x + width + 1 - text_width;
    unsigned top = y + (height + 1 - GLYPH_HEIGHT) / 2;
    uint16_t ink = percent <= 10 ? UI_DANGER : UI_TEXT;

    /* Clear the stock rectangle and the one-pixel terminal at x - 1. */
    gfx_fill(x - 1, y, width + 2, height + 1, 0);
    h9_lcd_window(left, top, x + width, top + GLYPH_HEIGHT - 1);
    uint8_t pixels[(4 * GLYPH_STEP - 1) * 2];
    for (unsigned row = 0; row < GLYPH_HEIGHT; ++row) {
        for (unsigned column = 0; column < text_width; ++column) {
            unsigned bit = column % GLYPH_STEP;
            unsigned pattern = glyphs[digits[column / GLYPH_STEP]] >> (row * GLYPH_WIDTH);
            uint16_t color = bit < GLYPH_WIDTH && (pattern & (4u >> bit)) ? ink : 0;
            pixels[column * 2] = (uint8_t)(color >> 8);
            pixels[column * 2 + 1] = (uint8_t)color;
        }
        h9_lcd_write(pixels, text_width * 2);
    }
    return 1;
}
