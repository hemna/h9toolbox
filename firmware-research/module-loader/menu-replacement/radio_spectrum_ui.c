#include "radio_spectrum_ui.h"
#include "app_theme.h"
#include "radio_scan.h"

enum { SUMMARY_Y = 21, PEAK_Y = 31, PLOT_BOTTOM = 91, PLOT_HEIGHT = 50, AXIS_Y = 95 };

static void draw_right(unsigned y, const char *text, const char *end, uint16_t color)
{
    unsigned length = (unsigned)(end - text);
    gfx_text(H9_WIDTH - UI_LEFT - 6 * length, y, text, length, 1, color, UI_BG);
}

static void draw_plot(const uint16_t *levels, const uint16_t *peaks, unsigned peak)
{
    unsigned floor = 511, top = 0;
    for (unsigned i = 0; i < RADIO_SPECTRUM_BINS; ++i) {
        if (levels[i] < floor) floor = levels[i];
        if (levels[i] > top) top = levels[i];
        if (peaks[i] > top) top = peaks[i];
    }
    if (top < floor + 40) top = floor + 40;
    for (unsigned i = 0; i < RADIO_SPECTRUM_BINS; ++i) {
        unsigned height = levels[i] > floor ? (levels[i] - floor) * PLOT_HEIGHT / (top - floor) : 0;
        unsigned peak_height = peaks[i] > floor ? (peaks[i] - floor) * PLOT_HEIGHT / (top - floor) : 0;
        if (height) gfx_fill(i * 2, PLOT_BOTTOM - height, 1, height, i == peak ? UI_ACCENT : UI_OK);
        gfx_fill(i * 2, PLOT_BOTTOM - peak_height, 1, 1, UI_HINT);
    }
}

static void draw_center_entry(const char *draft, unsigned invalid)
{
    ui_title("SPECTRUM CENTER");
    gfx_text(UI_LEFT, 30, "CENTER FREQUENCY", UI_CELLS, 1, UI_TEXT, UI_BG);
    gfx_text(UI_LEFT, 47, draft, 9, 2, UI_ACCENT, UI_BG);
    gfx_text(117, 52, "MHz", 3, 1, UI_TEXT, UI_BG);
    gfx_text(UI_LEFT, 77, "THREE DIGITS BEFORE DOT", UI_CELLS, 1, UI_DIM, UI_BG);
    if (invalid) gfx_text(UI_LEFT, 93, "CHECK DIGITS / RX RANGE", UI_CELLS, 1, UI_DANGER, UI_BG);
    ui_footer("MENU APPLY  BACK CANCEL");
}

void radio_spectrum_draw(const uint16_t *levels, const uint16_t *peaks, unsigned start,
                         unsigned step, unsigned center, unsigned peak, unsigned listening,
                         unsigned span, const char *draft, unsigned invalid)
{
    gfx_fill(0, 0, H9_WIDTH, H9_HEIGHT, UI_BG);
    if (draft) {
        draw_center_entry(draft, invalid);
        return;
    }

    ui_title(listening ? "SPECTRUM LISTEN" : "SPECTRUM");
    draw_plot(levels, peaks, peak);
    char text[16] = "CTR ";
    radio_scan_format_frequency(text + 4, center);
    gfx_text(UI_LEFT, SUMMARY_Y, text, UI_CELLS, 1, UI_TEXT, UI_BG);
    char span_text[] = "SPAN 0 MHz";
    span_text[5] = (char)('0' + span / 100000u);
    draw_right(SUMMARY_Y, span_text, span_text + sizeof span_text - 1, UI_DIM);

    char peak_text[16] = "PEAK --";
    if (peak < RADIO_SPECTRUM_BINS && (levels[peak] || peaks[peak]))
        radio_scan_format_frequency(peak_text + 5, start + peak * step);
    gfx_text(UI_LEFT, PEAK_Y, peak_text, UI_CELLS, 1, UI_HINT, UI_BG);

    radio_scan_format_frequency(text, start);
    gfx_text(UI_LEFT, AXIS_Y, text, UI_CELLS, 1, UI_TEXT, UI_BG);
    char *end_text = radio_scan_format_frequency(text, start + (RADIO_SPECTRUM_BINS - 1u) * step);
    draw_right(AXIS_Y, text, end_text, UI_TEXT);
    ui_footer(listening ? "MENU USE VFO BACK SCOPE" : "0-9 TUNE U/D SPAN MENU RX");
}
