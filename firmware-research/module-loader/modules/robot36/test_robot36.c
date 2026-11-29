/* Exercise the firmware's PCM-to-LCD path with an independent Robot 36
 * encoder. The fixture generates 320 by 240 source pixels and checks the
 * 160 by 120 RGB565 image that the H9 will display.
 */
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include "robot36.h"

enum { LCD_WIDTH = 160, LCD_HEIGHT = 120, SOURCE_HEIGHT = 240 };
static const double tau = 6.28318530717958647692;

struct signal {
    struct robot36 decoder;
    unsigned rate, samples, lines;
    unsigned frames, synchronized;
    uint64_t time_us;
    double phase;
    int noise;
    uint32_t random;
    uint16_t image[LCD_HEIGHT][LCD_WIDTH];
};

static void feed(struct signal *s, int16_t pcm)
{
    const int event = robot36_push(&s->decoder, pcm);
    if (s->frames) {
        assert(event == ROBOT36_DONE);
        return;
    }
    if (event == ROBOT36_SYNCED || event == ROBOT36_ROW)
        assert(robot36_receiving(&s->decoder));
    if (event == ROBOT36_SYNCED) s->synchronized = 1;
    if (event == ROBOT36_ROW || event == ROBOT36_DONE) {
        assert(s->synchronized);
        assert(s->lines < LCD_HEIGHT);
        assert(s->decoder.rows == s->lines + 1);
        for (unsigned x = 0; x < LCD_WIDTH; ++x) s->image[s->lines][x] = s->decoder.row[x];
        ++s->lines;
        if (event == ROBOT36_DONE) {
            assert(s->lines == LCD_HEIGHT);
            assert(!robot36_receiving(&s->decoder));
            ++s->frames;
        }
    }
}

static void tone(struct signal *s, double hz, unsigned us)
{
    s->time_us += us;
    const unsigned end = (unsigned)((s->time_us * s->rate + 500000) / 1000000);
    const double step = tau * hz / s->rate;
    for (; s->samples < end; ++s->samples) {
        int sample = (int)(sin(s->phase) * (s->noise ? 11000 : 24000));
        if (s->noise) {
            s->random = s->random * 1664525u + 1013904223u;
            sample += 3500 + 3 * ((int)(s->random >> 24) - 128);
        }
        feed(s, (int16_t)sample);
        s->phase += step;
        if (s->phase >= tau) s->phase -= tau;
    }
}

static void vis(struct signal *s, unsigned mode, unsigned bad_parity, unsigned stop_hz)
{
    tone(s, 1900, 300000);
    assert(robot36_receiving(&s->decoder));
    tone(s, 1200, 10000);
    tone(s, 1900, 300000);
    tone(s, 1200, 30000);
    unsigned odd = 0;
    for (unsigned i = 0; i < 7; ++i) {
        const unsigned bit = mode >> i & 1;
        tone(s, bit ? 1100 : 1300, 30000);
        odd ^= bit;
    }
    tone(s, (odd ^ bad_parity) ? 1100 : 1300, 30000);
    tone(s, stop_hz, 30000);
}

/* Four color bars in standard Y'CbCr. The luma modulation in the lower
 * half lets the test distinguish a complete frame from a repeated row. */
static const unsigned bars[4][3] = {
    {100, 110, 196}, {135, 86, 80}, {98, 190, 95}, {160, 128, 128},
};

static void image(struct signal *s)
{
    for (unsigned y = 0; y < SOURCE_HEIGHT; ++y) {
        tone(s, 1200, 9000);
        tone(s, 1500, 3000);
        for (unsigned bar = 0; bar < 4; ++bar) {
            const unsigned luma = bars[bar][0] - (y >= 120 ? 34 : 0);
            tone(s, 1500 + 800.0 * luma / 255, 22000);
        }
        tone(s, y % 2 ? 2300 : 1500, 4500);
        tone(s, 1900, 1500);
        for (unsigned bar = 0; bar < 4; ++bar) {
            const unsigned chroma = bars[bar][y % 2 ? 1 : 2];
            tone(s, 1500 + 800.0 * chroma / 255, 11000);
        }
    }
}

static unsigned clamp(double v)
{
    if (v < 0) return 0;
    if (v > 255) return 255;
    return (unsigned)(v + 0.5);
}

static int near(unsigned actual, unsigned expected, int tolerance)
{
    const int difference = (int)actual - (int)expected;
    return difference >= -tolerance && difference <= tolerance;
}

static void check_chart(const struct signal *s, unsigned row)
{
    for (unsigned bar = 0; bar < 4; ++bar) {
        const double y = bars[bar][0] - (row >= 60 ? 34 : 0);
        const double cb = (double)bars[bar][1] - 128;
        const double cr = (double)bars[bar][2] - 128;
        const uint16_t color = s->image[row][bar * 40 + 20];
        const unsigned red = color >> 11;
        const unsigned green = color >> 5 & 63;
        const unsigned blue = color & 31;
        if (!near(red, clamp(y + 1.402 * cr) >> 3, 4) ||
            !near(green, clamp(y - 0.344136 * cb - 0.714136 * cr) >> 2, 7) ||
            !near(blue, clamp(y + 1.772 * cb) >> 3, 4)) {
            fprintf(stderr, "Robot 36 color mismatch at %u Hz, row %u bar %u: RGB565 %04x\n",
                    s->rate, row, bar, (unsigned)color);
            assert(0);
        }
    }
}

static void decode_chart(unsigned rate)
{
    struct signal s = {.rate = rate, .noise = rate == 12000, .random = 1};
    assert(robot36_init(&s.decoder, rate));
    tone(&s, 1000, 23000);
    assert(!robot36_receiving(&s.decoder));
    if (rate == 16000) {
        /* Receiver stays armed after a different SSTV mode. */
        vis(&s, 0x0c, 0, 1200);
        tone(&s, 1500, 30000);
        assert(!s.synchronized);
    }
    vis(&s, 8, 0, 1200);
    image(&s);
    /* Give DSP filters time to deliver the final chroma samples. */
    tone(&s, 1000, 2000);
    if (!s.synchronized || s.frames != 1 || s.lines != LCD_HEIGHT) {
        fprintf(stderr, "Robot 36 frame incomplete at %u Hz (%u rows)\n", rate, s.lines);
        assert(0);
    }
    check_chart(&s, 10);
    check_chart(&s, 85);
    check_chart(&s, LCD_HEIGHT - 1);
}

static void reject_vis(unsigned mode, unsigned bad_parity, unsigned stop_hz)
{
    struct signal s = {.rate = 12000};
    assert(robot36_init(&s.decoder, s.rate));
    vis(&s, mode, bad_parity, stop_hz);
    tone(&s, 1200, 9000);
    tone(&s, 1500, 91000);
    assert(!s.synchronized && !s.lines && !s.frames);
    assert(!robot36_receiving(&s.decoder));
}

int main(void)
{
    struct robot36 invalid;
    assert(!robot36_init(&invalid, 7999));
    assert(!robot36_init(&invalid, 16001));
    reject_vis(0x0c, 0, 1200);
    reject_vis(8, 1, 1200);
    reject_vis(8, 0, 1700);
    decode_chart(8000);
    decode_chart(9524);
    decode_chart(11025);
    decode_chart(12000);
    decode_chart(16000);
    puts("Robot 36 VIS, scanline timing, RGB565 colors, and 120 LCD rows passed.");
    return 0;
}
