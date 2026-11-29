#include "robot36.h"
#include <stddef.h>

void *memset(void *, int, size_t);

enum { LEADER, BREAK, SECOND_LEADER, START, VIS, FRAME, COMPLETE };
enum {
    TICK = 2000,                 /* one sample; a half millisecond is rate units */
    PORCH = 6, LUMA = 176, SEPARATOR = 9, COLOR_PORCH = 3, CHROMA = 88,
    COLOR_START = PORCH + LUMA + SEPARATOR + COLOR_PORCH,
    LINE_END = COLOR_START + CHROMA,
    PIXEL_SCALE = 2 * ROBOT36_WIDTH
};

/* Unsigned turn angle in Q16 for cosine -1 through +1 in 1/32 steps. */
static const uint16_t phase[] = {
    32768, 30154, 29061, 28215, 27497, 26859, 26276, 25737,
    25230, 24749, 24291, 23850, 23426, 23015, 22615, 22226,
    21845, 21473, 21107, 20748, 20393, 20044, 19699, 19358,
    19020, 18684, 18351, 18020, 17691, 17363, 17036, 16710,
    16384, 16058, 15732, 15405, 15077, 14748, 14417, 14084,
    13748, 13410, 13069, 12724, 12375, 12020, 11661, 11295,
    10923, 10542, 10153, 9753, 9342, 8918, 8477, 8019,
    7538, 7031, 6492, 5909, 5271, 4553, 3707, 2614,
    0,
};

static unsigned tone(struct robot36 *d, int16_t sample)
{
    /* Slow DC rejection, then the least-squares coefficient for the local
     * sinusoid identity x[n-1] + x[n+1] = 2*cos(w)*x[n]. Two successive
     * centres keep the estimate usable when either centre is at a zero. */
    int32_t pcm = (int32_t)sample * 256;
    d->dc += (pcm - d->dc) / 128;
    int32_t x = (pcm - d->dc) / 32768;
    int32_t a = d->recent[0], b = d->recent[1], c = d->recent[2];
    d->recent[0] = b;
    d->recent[1] = c;
    d->recent[2] = x;
    int32_t energy = b * b + c * c;
    int32_t correlation = b * (a + c) + c * (b + x);
    /* Average before division so a noisy sample near two zero crossings
     * cannot outweigh the surrounding samples with more signal energy. */
    d->energy = (d->energy + energy) / 2;
    d->correlation = (d->correlation + correlation) / 2;
    if (d->energy < 4) return 0;
    int32_t cosine = d->correlation * 1024 / d->energy + 2048;
    if (cosine <= 0) return d->rate / 2;
    if (cosine >= 4096) return 0;
    unsigned i = (unsigned)cosine >> 6;
    unsigned fraction = (unsigned)cosine & 63u;
    unsigned turns = phase[i] - ((phase[i] - phase[i + 1]) * fraction + 32) / 64;
    return (turns * d->rate + 32768) / 65536;
}

static unsigned near(unsigned hz, unsigned centre, unsigned tolerance)
{
    return hz >= centre - tolerance && hz <= centre + tolerance;
}

static void state(struct robot36 *d, unsigned next)
{
    d->state = next;
    d->age = d->evidence = d->gap = 0;
}

static unsigned accumulate(unsigned score, unsigned match)
{
    if (match) return score + TICK;
    return score >= 2 * TICK ? score - 2 * TICK : 0;
}

static void header(struct robot36 *d, unsigned hz)
{
    unsigned rate = d->rate;
    unsigned leader = near(hz, 1900, 115), sync = near(hz, 1200, 65);

    switch (d->state) {
    case LEADER:
    case SECOND_LEADER:
        d->evidence = accumulate(d->evidence, leader);
        if (d->evidence >= 400 * rate) {
            state(d, d->state == LEADER ? BREAK : START);
        } else if (d->state == SECOND_LEADER && d->age > 540 * rate) {
            state(d, LEADER);
        }
        break;
    case BREAK:
    case START:
        d->evidence = accumulate(d->evidence, sync);
        d->gap = leader ? 0 : d->gap + TICK;
        if (d->evidence >= 6 * rate) {
            if (d->state == BREAK) {
                state(d, SECOND_LEADER);
            } else {
                unsigned detected = d->evidence;
                state(d, VIS);
                d->age = detected;
                d->vis_center = 90 * rate; /* 45 ms from start-bit onset */
                d->vis_bit = 0;
            }
        } else if (d->gap > 30 * rate || d->age > 800 * rate) {
            state(d, LEADER);
        }
        break;
    case VIS:
        /* Robot 36 uses VIS 8, LSB first, with one even-parity bit set.
         * Read the middle 12 ms of each bit, then verify the 1200 Hz stop. */
        if (d->age + 12 * rate >= d->vis_center) {
            unsigned expect = d->vis_bit == 8 ? 1200 :
                              (0x88u >> d->vis_bit) & 1u ? 1100 : 1300;
            if (near(hz, expect, 55)) d->evidence += TICK;
            if (d->age >= d->vis_center + 12 * rate) {
                if (d->evidence < 16 * rate) {
                    state(d, LEADER);
                } else if (d->vis_bit == 8) {
                    state(d, FRAME);
                    d->rows = 0;
                    d->line_time = d->sync_run = d->line_open = 0;
                    d->seen_line = d->red_ready = 0;
                } else {
                    ++d->vis_bit;
                    d->vis_center += 60 * rate;
                    d->evidence = 0;
                }
            }
        }
        break;
    }
}

static unsigned pixel_hz(unsigned hz)
{
    return hz < 1500 ? 1500 : hz > 2300 ? 2300 : hz;
}

static void sample_pixel(struct robot36 *d, uint8_t *pixels, unsigned time, unsigned duration, unsigned hz)
{
    unsigned position = time * PIXEL_SCALE;
    if (d->column >= ROBOT36_WIDTH || position < d->next_pixel) return;
    /* Interpolate the two estimates around the centre of each LCD pixel.
     * The shortest interval is still longer than one input sample. */
    int32_t current = pixel_hz(hz);
    unsigned overshoot = position - d->next_pixel;
    if (overshoot > TICK * PIXEL_SCALE) overshoot = TICK * PIXEL_SCALE;
    int32_t delta = (int32_t)pixel_hz(d->previous_hz) - current;
    current += delta * (int32_t)overshoot / (TICK * PIXEL_SCALE);
    pixels[d->column++] = (uint8_t)(((current - 1500) * 255 + 400) / 800);
    d->next_pixel += 2 * duration;
}

static unsigned clamp_channel(int y)
{
    return y < 0 ? 0 : y > 255 ? 255 : (unsigned)y;
}

static enum robot36_event finish_line(struct robot36 *d)
{
    d->line_open = 0;
    if (d->column != ROBOT36_WIDTH) {
        d->red_ready = 0;
        return ROBOT36_SYNCED;
    }
    if (near(d->separator, 1500, 200)) {
        for (unsigned x = 0; x < ROBOT36_WIDTH; ++x) {
            d->even_y[x] = d->y[x];
            d->red[x] = d->chroma[x];
        }
        d->red_ready = 1;
    } else if (near(d->separator, 2300, 200) && d->red_ready) {
        d->red_ready = 0;
        /* Robot 36 shares chroma between consecutive scanlines. Average
         * both luma rows for a 160x120 image on the radio's 160x128 LCD. */
        for (unsigned x = 0; x < ROBOT36_WIDTH; ++x) {
            int y = (d->even_y[x] + d->y[x] + 1) / 2;
            int cr = (int)d->red[x] - 128, cb = (int)d->chroma[x] - 128;
            unsigned r = clamp_channel(y + 359 * cr / 256);
            unsigned g = clamp_channel(y - (88 * cb + 183 * cr) / 256);
            unsigned b = clamp_channel(y + 454 * cb / 256);
            d->row[x] = (uint16_t)((r >> 3) << 11 | (g >> 2) << 5 | b >> 3);
        }
        if (++d->rows == ROBOT36_HEIGHT) {
            state(d, COMPLETE);
            return ROBOT36_DONE;
        }
        return ROBOT36_ROW;
    } else {
        d->red_ready = 0;
    }
    return ROBOT36_SYNCED;
}

static enum robot36_event frame(struct robot36 *d, unsigned hz)
{
    unsigned rate = d->rate;
    d->line_time += TICK;
    if (!d->line_open) {
        /* Find the end of the 1200 Hz sync pulse on every line, including
         * the first, when the VIS stop and the raster sync share a tone. */
        if (near(d->filtered_hz, 1200, 130)) d->sync_run += TICK;
        else if (d->filtered_hz >= 1375) {
            if (d->sync_run >= 8 * rate &&
                (!d->seen_line || d->line_time >= 290 * rate)) {
                if (d->seen_line && d->line_time > 320 * rate) d->red_ready = 0;
                d->line_time = 4 * TICK; /* account for the sync discriminator smoothing */
                d->line_open = d->seen_line = 1;
                d->column = 0;
                d->next_pixel = LUMA * rate;
                d->separator = 0;
            }
            d->sync_run = 0;
        } else if (d->filtered_hz < 1070) {
            d->sync_run = accumulate(d->sync_run, 0);
        }
        if (d->line_time > 900 * rate) {
            state(d, LEADER);
            return ROBOT36_SEARCH;
        }
        return ROBOT36_SYNCED;
    }

    unsigned t = d->line_time;
    if (t >= LINE_END * rate) return finish_line(d);
    if (t >= COLOR_START * rate) {
        sample_pixel(d, d->chroma, t - COLOR_START * rate, CHROMA * rate, hz);
    } else if (t >= (PORCH + LUMA) * rate) {
        if (t >= (PORCH + LUMA + 4) * rate && !d->separator)
            d->separator = d->filtered_hz;
        d->column = 0;
        d->next_pixel = CHROMA * rate;
    } else if (t >= PORCH * rate) {
        sample_pixel(d, d->y, t - PORCH * rate, LUMA * rate, hz);
    }
    return ROBOT36_SYNCED;
}

int robot36_init(struct robot36 *d, unsigned sample_rate)
{
    memset(d, 0, sizeof *d);
    if (sample_rate < 8000 || sample_rate > 16000) return 0;
    d->rate = sample_rate;
    return 1;
}

enum robot36_event robot36_push(struct robot36 *d, int16_t sample)
{
    if (!d->rate) return ROBOT36_SEARCH;
    if (d->state == COMPLETE) return ROBOT36_DONE;

    unsigned hz = tone(d, sample);
    d->filtered_hz = (3 * d->filtered_hz + hz + 2) / 4;
    enum robot36_event result;
    if (d->state == FRAME) {
        result = frame(d, hz);
    } else {
        d->age += TICK;
        header(d, d->filtered_hz);
        result = d->state == FRAME ? ROBOT36_SYNCED : ROBOT36_SEARCH;
    }
    d->previous_hz = hz;
    return result;
}

unsigned robot36_receiving(const struct robot36 *d)
{
    return d->state > LEADER && d->state < COMPLETE;
}
