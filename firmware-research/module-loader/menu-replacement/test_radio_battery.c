#include <assert.h>
#include <stdint.h>
#include <stdio.h>

static unsigned measured_cv;
#define RADIO_BATTERY_CENTIVOLTS measured_cv
#include "radio_battery.c"

static unsigned clears, rows, x_start, x_end, y_start, y_end, width;
static uint16_t text[5][15];

void gfx_fill(unsigned x, unsigned y, unsigned w, unsigned h, uint16_t color)
{
    assert(x == 139 && y == 26 && w == 16 && h == 10 && color == 0);
    ++clears;
}

void h9_lcd_window(unsigned x, unsigned y, unsigned last_x, unsigned last_y)
{
    x_start = x;
    x_end = last_x;
    y_start = y;
    y_end = last_y;
    width = x_end - x_start + 1;
    assert(rows == 5 || rows == 0);
    rows = 0;
}

void h9_lcd_write(const void *data, unsigned length)
{
    const uint8_t *bytes = data;
    assert(rows < 5 && width <= 15 && length == width * 2);
    for (unsigned x = 0; x < width; ++x) text[rows][x] = (bytes[x * 2] << 8) | bytes[x * 2 + 1];
    ++rows;
}

static void expect_shape(const char *const shape[5], uint16_t color)
{
    assert(x_end == 154 && y_start == 28 && y_end == 32 && rows == 5);
    for (unsigned y = 0; y < 5; ++y) {
        for (unsigned x = 0; x < width; ++x)
            assert(text[y][x] == (shape[y][x] == '#' ? color : 0));
        assert(shape[y][width] == '\0');
    }
}

int main(void)
{
    assert(radio_battery_percent(0) == 0);
    assert(radio_battery_percent(669) == 0);
    assert(radio_battery_percent(695) == 5);
    assert(radio_battery_percent(720) == 10);
    assert(radio_battery_percent(735) == 19);
    assert(radio_battery_percent(760) == 50);
    assert(radio_battery_percent(824) == 100);
    assert(radio_battery_percent(1000) == 100);
    for (unsigned v = 601; v <= 900; ++v)
        assert(radio_battery_percent(v) >= radio_battery_percent(v - 1));

    assert(!radio_battery_draw(140, 26, 14, 9));
    measured_cv = 824;
    assert(!radio_battery_draw(147, 26, 14, 9));
    assert(!radio_battery_draw(140, 120, 14, 9));
    assert(!radio_battery_draw(0, 26, 14, 9));
    assert(!radio_battery_draw(140, 26, 12, 9));
    assert(clears == 0 && rows == 0);

    assert(radio_battery_draw(140, 26, 14, 9));
    assert(x_start == 140 && width == 15);
    const char *const full[] = { ".#. ### ### #.#", "##. #.# #.# ..#", ".#. #.# #.# .#.",
                                ".#. #.# #.# #..", "### ### ### #.#" };
    expect_shape(full, 0xffff);

    measured_cv = 720;
    assert(radio_battery_draw(140, 26, 14, 9));
    assert(x_start == 144 && width == 11);
    const char *const low[] = { ".#. ### #.#", "##. #.# ..#", ".#. #.# .#.",
                               ".#. #.# #..", "### ### #.#" };
    expect_shape(low, 0xf800);

    measured_cv = 722;
    assert(radio_battery_draw(140, 26, 14, 9));
    assert(text[0][1] == 0xffff && clears == 3);
    puts("Battery percentage curve, renderer bounds, glyphs, and low-color threshold passed.");
    return 0;
}
