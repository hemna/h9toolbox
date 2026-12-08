/* Host-only tests for fleet placement, board bounds and CPU play. */
#include <assert.h>
#include <stdint.h>
static uint32_t tick;
#define TICK tick
#include "sf_core.c"
#include "sf_cpu.c"

void h9_delay(unsigned delay) { tick += delay / 10; }
unsigned h9_key(void) { return H9_KEY_NONE; }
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
    for (unsigned seed = 0; seed < 250; ++seed) {
        tick = seed;
        sf_init();
        assert(SF->myhp == 20 && SF->enhp == 20);
        sf_board();
        for (unsigned y = 0; y < N && SF->myhp && SF->enhp; ++y) {
            for (unsigned x = 0; x < N && SF->myhp && SF->enhp; ++x) {
                if (AT(SF->en, x, y) != C_WATER) continue;
                SF->cx = (int8_t)x;
                SF->cy = (int8_t)y;
                sf_cpu_fire();
            }
        }
        assert(SF->myhp == 0 || SF->enhp == 0);
    }
}
