/* Host-only tests for table bounds, physics and the radio snapshot format. */
#include <assert.h>
#include <stdint.h>
#include <string.h>
static uint32_t tick;
#define TICK tick
#include "pl_core.c"

void h9_delay(unsigned delay) { tick += delay / 10; }
unsigned h9_key(void) { return H9_KEY_NONE; }
void gfx_wait_release(void) {}
void gfx_fill(unsigned x, unsigned y, unsigned width, unsigned height, uint16_t color)
{
    (void)color;
    assert(x + width <= H9_WIDTH && y + height <= H9_HEIGHT);
}
unsigned gfx_text(unsigned x, unsigned y, const char *value, unsigned max,
                  unsigned scale, uint16_t fg, uint16_t bg)
{
    (void)value; (void)max; (void)scale; (void)fg; (void)bg;
    assert(x < H9_WIDTH && y < H9_HEIGHT);
    return x;
}

int main(void)
{
    for (unsigned angle = 0; angle < 360; angle += 5) {
        for (unsigned power = 2; power < 12; ++power) {
            pl_reset();
            pl_render();
            pl_strike(angle, power);
            unsigned steps = 0;
            while (pl_step() && !pl_ended()) {
                assert(steps++ < 250);
                for (unsigned i = 0; i < MAX_BALLS; ++i) {
                    int vx = PL->balls[i].vx, vy = PL->balls[i].vy;
                    assert(vx < 10000 && vx > -10000 && vy < 10000 && vy > -10000);
                }
            }
            pl_after_rest();
            uint8_t snapshot[2 * MAX_BALLS], round_trip[2 * MAX_BALLS];
            pl_pack_sync(snapshot);
            unsigned result = PL->state;
            pl_reset();
            assert(pl_apply_sync(snapshot, result));
            pl_pack_sync(round_trip);
            assert(memcmp(snapshot, round_trip, sizeof snapshot) == 0);
            assert(PL->state == result);
            struct pl before = *PL;
            snapshot[0] = 0xff; /* An absent cue ball is an invalid resting state. */
            assert(!pl_apply_sync(snapshot, result));
            assert(memcmp(&before, PL, sizeof before) == 0);
        }
    }
}
