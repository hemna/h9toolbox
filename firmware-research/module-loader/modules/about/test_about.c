#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint32_t dispatch, band_range, screen_hook, launch_hook;
static unsigned reads;
static uint32_t instruction(uint32_t address)
{
    ++reads;
    switch (address) {
    case 0x01e819f0u: return dispatch;
    case 0x01e56716u: return band_range;
    case 0x01e8857eu: return screen_hook;
    case 0x01e88588u: return launch_hook;
    default: assert(0); return 0;
    }
}

#define ABOUT_HOST_TEST
#include "about.c"

static char rows[6][20];
void gfx_fill(unsigned x, unsigned y, unsigned w, unsigned h, uint16_t color)
{ (void)x; (void)y; (void)w; (void)h; (void)color; }
unsigned gfx_text(unsigned x, unsigned y, const char *s, unsigned n, unsigned scale, uint16_t fg, uint16_t bg)
{
    (void)scale; (void)fg; (void)bg;
    if (x > UI_LEFT) {
        assert(y >= 25 && (y - 25) % 14 == 0 && (y - 25) / 14 < 6);
        assert(n == strlen(s) && n < sizeof rows[0]);
        strcpy(rows[(y - 25) / 14], s);
    }
    return x + 6 * n;
}
void gfx_wait_release(void) {}
unsigned gfx_wait_key(void) { return H9_KEY_BACK; }

int main(void)
{
    struct h9_api api = {.version = 5};
    const unsigned releases[] = {10, 11, 12, 14, 15};
    for (unsigned i = 0; i < sizeof releases / sizeof releases[0]; ++i) {
        unsigned rc = releases[i];
        api.firmware = rc << 24 | 0x10au;
        for (unsigned flags = 0; flags < 8; ++flags) {
            dispatch = flags & 1 ? (flags & 2 ? 0x30b1eac1u : 0x30afeac1u) : 0x92e2047fu;
            band_range = flags & 2 ? 0x8c2eeac1u : 0xc0f0ffc5u;
            screen_hook = flags & 4 ? 0xfe56eabeu : 0x8d68eabfu;
            launch_hook = flags & 4 ? 0xfe9eeabeu : 0x8e39eabfu;
            assert(module_main(&api, 1) == 0);
            char version[20]; snprintf(version, sizeof version, "V0.1.10-RC%u", rc);
            assert(!strcmp(rows[0], version));
            assert(!strcmp(rows[1], flags & 1 ? "INCLUDED" : "EXCLUDED"));
            assert(!strcmp(rows[2], "INCLUDED") && !strcmp(rows[3], "INCLUDED"));
            assert(!strcmp(rows[4], flags & 2 ? "INCLUDED" : "EXCLUDED"));
            assert(!strcmp(rows[5], flags & 4 ? "INCLUDED" : "EXCLUDED"));
        }
    }
#ifdef ABOUT_RELEASE
    unsigned major, minor, patch, candidate = 0;
    assert(sscanf(ABOUT_RELEASE, "%u.%u.%u-rc.%u", &major, &minor, &patch, &candidate) >= 3);
    api.firmware = candidate << 24 | major << 16 | minor << 8 | patch;
    /* The Full install must still identify its features when VERSION advances. */
    module_main(&api, 1);
    for (unsigned i = 1; i < 6; ++i) assert(!strcmp(rows[i], "INCLUDED"));
#endif
    api.firmware = 0x0c00010au;
    dispatch = band_range = launch_hook = 0;
    module_main(&api, 1);
    assert(!strcmp(rows[1], "UNKNOWN") && !strcmp(rows[4], "UNKNOWN") && !strcmp(rows[5], "UNKNOWN"));
    reads = 0;
    api.firmware = 0x7f090909u;
    module_main(&api, 1);
    for (unsigned i = 1; i < 6; ++i) assert(!strcmp(rows[i], "UNKNOWN"));
    api.version = 1;
    module_main(&api, 1);
    assert(!strcmp(rows[0], "UNKNOWN") && !reads);
    puts("About feature rows passed");
}
