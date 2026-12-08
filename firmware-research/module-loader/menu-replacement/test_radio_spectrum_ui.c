#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "app_theme.h"
#include "radio_spectrum_ui.h"

struct text_call {
    unsigned x, y, width, scale;
    uint16_t color;
    char text[27];
};

static struct text_call calls[12];
static unsigned count, plot_cells;

void gfx_fill(unsigned x, unsigned y, unsigned w, unsigned h, uint16_t color)
{
    (void)color;
    assert(x + w <= H9_WIDTH && y + h <= H9_HEIGHT);
    if (w == 1 && y >= 41 && y <= 91) plot_cells++;
}

unsigned gfx_text(unsigned x, unsigned y, const char *text, unsigned max, unsigned scale, uint16_t fg, uint16_t bg)
{
    (void)bg;
    unsigned length = (unsigned)strlen(text);
    assert(length <= max && length < sizeof calls[0].text && count < sizeof calls / sizeof *calls);
    unsigned width = length * 6 * scale;
    assert(x + width <= H9_WIDTH && y + 8 * scale <= H9_HEIGHT);
    for (unsigned i = 0; i < count; ++i) {
        const struct text_call *previous = &calls[i];
        if (y < previous->y + 8 * previous->scale && previous->y < y + 8 * scale)
            assert(x >= previous->x + previous->width || previous->x >= x + width);
    }
    calls[count] = (struct text_call){ .x = x, .y = y, .width = width, .scale = scale, .color = fg };
    strcpy(calls[count++].text, text);
    return x + width;
}

static const struct text_call *find(const char *text)
{
    for (unsigned i = 0; i < count; ++i) if (!strcmp(calls[i].text, text)) return &calls[i];
    return NULL;
}

static void check_range(const char *first, const char *last)
{
    const struct text_call *left = find(first), *right = find(last);
    assert(left && right && left->y == right->y);
    assert(left->x == UI_LEFT && right->x + right->width == H9_WIDTH - UI_LEFT);
    assert(left->x + left->width < right->x);
}

int main(void)
{
    uint16_t levels[RADIO_SPECTRUM_BINS] = {0}, peaks[RADIO_SPECTRUM_BINS] = {0};
    levels[20] = 60;
    peaks[20] = 70;
    radio_spectrum_draw(levels, peaks, 14412345, 5063, 14612345, 20, 0, 400000, NULL, 0);
    assert(find("CTR 146.12345") && find("SPAN 4 MHz") && find("PEAK 145.13605"));
    check_range("144.12345", "148.12322");
    assert(plot_cells >= RADIO_SPECTRUM_BINS);

    count = plot_cells = 0;
    radio_spectrum_draw(levels, peaks, 59700000, 3797, 60000000, 79, 1, 300000, NULL, 0);
    assert(find("SPECTRUM LISTEN") && find("CTR 600.00000") && find("PEAK --"));
    assert(find("MENU USE VFO BACK SCOPE"));
    check_range("597.00000", "599.99963");

    count = plot_cells = 0;
    radio_spectrum_draw(NULL, NULL, 0, 0, 0, 0, 0, 0, "146.52---", 1);
    const struct text_call *draft = find("146.52---"), *error = find("CHECK DIGITS / RX RANGE");
    assert(find("SPECTRUM CENTER") && draft && draft->scale == 2);
    assert(error && error->color == UI_DANGER);
    assert(find("MENU APPLY  BACK CANCEL") && plot_cells == 0);
    puts("Toolbox Spectrum labels fit the graph, with exact bounds, center, span and keypad entry.");
    return 0;
}
