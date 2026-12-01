#ifndef H9_ROBOT36_H
#define H9_ROBOT36_H

#include <stdint.h>

enum { ROBOT36_WIDTH = 160, ROBOT36_HEIGHT = 120 };

enum robot36_event { ROBOT36_SEARCH, ROBOT36_SYNCED, ROBOT36_ROW, ROBOT36_DONE };

struct robot36 {
    uint16_t row[ROBOT36_WIDTH];
    unsigned rows;
    unsigned rate, state, age, evidence, gap, vis_center, vis_bit;
    unsigned line_time, sync_run, column, next_pixel, separator;
    unsigned line_open, seen_line, red_ready;
    unsigned filtered_hz, previous_hz;
    int32_t dc, correlation, energy;
    int16_t recent[3];
    uint8_t y[ROBOT36_WIDTH], even_y[ROBOT36_WIDTH];
    uint8_t chroma[ROBOT36_WIDTH], red[ROBOT36_WIDTH];
};

/* Mono signed PCM at 8000–16000 samples/s. Returns 0 for unsupported rates. */
int robot36_init(struct robot36 *decoder, unsigned sample_rate);

/* ROW and DONE supply a row of RGB565 pixels at index rows - 1. DONE stays
 * latched until init. SEARCH after SYNCED indicates a lost frame. */
enum robot36_event robot36_push(struct robot36 *decoder, int16_t sample);

/* Hold the tuner still while acquiring a recognized header or frame. */
unsigned robot36_receiving(const struct robot36 *decoder);

#endif
