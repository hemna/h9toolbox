/* Run PassLock with the shared renderer and key-wait functions. */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "passlock.c"

/* The firmware's freestanding memory helpers have different signatures. */
#define memcpy h9_test_memcpy
#define memset h9_test_memset
#include "../common/gfx.c"
#undef memset
#undef memcpy

static uint16_t screen[H9_HEIGHT][H9_WIDTH];
static unsigned lcd_x, lcd_y, lcd_width, lcd_height, lcd_pixels;

void h9_lcd_window(unsigned x0, unsigned y0, unsigned x1, unsigned y1)
{
    assert(lcd_pixels == lcd_width * lcd_height);
    assert(x0 <= x1 && x1 < H9_WIDTH && y0 <= y1 && y1 < H9_HEIGHT);
    lcd_x = x0;
    lcd_y = y0;
    lcd_width = x1 - x0 + 1;
    lcd_height = y1 - y0 + 1;
    lcd_pixels = 0;
}

void h9_lcd_write(const void *buffer, unsigned length)
{
    assert(length && length <= 128 && length % 2 == 0);
    assert(lcd_pixels + length / 2 <= lcd_width * lcd_height);
    const uint8_t *bytes = buffer;
    for (unsigned i = 0; i < length; i += 2, ++lcd_pixels) {
        unsigned x = lcd_x + lcd_pixels % lcd_width;
        unsigned y = lcd_y + lcd_pixels / lcd_width;
        screen[y][x] = (uint16_t)((bytes[i] << 8) | bytes[i + 1]);
    }
}

static void expect_text(unsigned x, unsigned y, const char *text, unsigned scale, uint16_t fg)
{
    for (; *text; ++text, x += 6 * scale) {
        const uint8_t *rows = glyph(*text);
        assert(x + 6 * scale <= H9_WIDTH && y + 8 * scale <= H9_HEIGHT);
        for (unsigned row = 0; row < 8; ++row) {
            for (unsigned col = 0; col < 6; ++col) {
                unsigned set = row < 7 && col < 5 && (rows[row] & (1u << (4 - col)));
                uint16_t color = set ? fg : UI_BG;
                for (unsigned dy = 0; dy < scale; ++dy)
                    for (unsigned dx = 0; dx < scale; ++dx)
                        assert(screen[y + row * scale + dy][x + col * scale + dx] == color);
            }
        }
    }
}

struct step {
    unsigned key;
    const char *title;
    const char *mask;
    const char *footer;
};

enum { KEY_HELD_MS = 8, KEY_GAP_MS = 8 };
static const struct step *script;
static unsigned script_length, position, press_at, clock_ms, key_checked, incorrect_count;

unsigned h9_key(void)
{
    if (position == script_length || clock_ms < press_at) return H9_KEY_NONE;

    if (clock_ms >= press_at + KEY_HELD_MS) {
        assert(key_checked);
        ++position;
        press_at = clock_ms + KEY_GAP_MS;
        key_checked = 0;
        return H9_KEY_NONE;
    }

    const struct step *action = &script[position];
    if (!key_checked) {
        expect_text(UI_LEFT, UI_TITLE_Y, action->title, 1, UI_ACCENT);
        if (action->mask) expect_text(56, 58, action->mask, 2, UI_ACCENT);
        if (action->footer) expect_text(UI_LEFT, UI_FOOT_Y, action->footer, 1, UI_HINT);
        key_checked = 1;
    }
    return action->key;
}

void h9_delay(unsigned milliseconds)
{
    clock_ms += milliseconds;
    assert(clock_ms < 5000);
    if (milliseconds > 2) {
        expect_text(UI_LEFT, UI_TITLE_Y, "SESSION LOCKED", 1, UI_ACCENT);
        expect_text(UI_LEFT, UI_FOOT_Y, "INCORRECT PIN", 1, UI_HINT);
        ++incorrect_count;
        /* Present the next key only after the error screen has finished. */
        press_at = clock_ms + KEY_GAP_MS;
    }
}

static void run(const struct step *actions, unsigned count, unsigned incorrect)
{
    memset(screen, 0, sizeof screen);
    script = actions;
    script_length = count;
    position = clock_ms = key_checked = incorrect_count = 0;
    press_at = KEY_GAP_MS;
    assert(module_main(NULL, 0) == 0);
    assert(position == count && incorrect_count == incorrect);
    assert(lcd_pixels == lcd_width * lcd_height);
}

#define KEY_DIGIT(n) ((n) + 2)
#define PRESS(key, title, mask) { key, title, mask, NULL }
#define PIN(title, a, b, c, d) \
    PRESS(KEY_DIGIT(a), title, "----"), PRESS(KEY_DIGIT(b), title, "*---"), \
    PRESS(KEY_DIGIT(c), title, "**--"), PRESS(KEY_DIGIT(d), title, "***-")
#define START PRESS(H9_KEY_MENU, "PASSLOCK", NULL)
#define RUN(actions, incorrect) run(actions, sizeof actions / sizeof *actions, incorrect)

int main(void)
{
    static const struct step cancel_setup[] = {
        START,
        PRESS(KEY_DIGIT(0), "SET PIN", "----"),
        { H9_KEY_BACK, "SET PIN", "*---", "MENU OK  BACK CANCEL" },
    };
    RUN(cancel_setup, 0);

    static const struct step cancel_confirmation[] = {
        START, PIN("SET PIN", 0, 5, 0, 9),
        PRESS(H9_KEY_MENU, "SET PIN", "****"),
        PRESS(H9_KEY_BACK, "CONFIRM PIN", "----"),
    };
    RUN(cancel_confirmation, 0);

    static const struct step mismatch[] = {
        START, PIN("SET PIN", 0, 5, 0, 9),
        PRESS(H9_KEY_MENU, "SET PIN", "****"),
        PIN("CONFIRM PIN", 0, 5, 0, 8),
        PRESS(H9_KEY_MENU, "CONFIRM PIN", "****"),
        { H9_KEY_MENU, "CONFIRM PIN", "****", "PINS DIFFER  PRESS A KEY" },
    };
    RUN(mismatch, 0);

    static const struct step recover[] = {
        START, PIN("SET PIN", 0, 5, 0, 9),
        PRESS(H9_KEY_MENU, "SET PIN", "****"),
        PIN("CONFIRM PIN", 0, 5, 0, 9),
        PRESS(H9_KEY_MENU, "CONFIRM PIN", "****"),
        PRESS(KEY_DIGIT(3), "SESSION LOCKED", "----"),
        PRESS(H9_KEY_MENU, "SESSION LOCKED", "*---"),
        { H9_KEY_BACK, "SESSION LOCKED", "*---", "MENU OK  BACK CLEAR" },
        PIN("SESSION LOCKED", 0, 5, 0, 8),
        PRESS(H9_KEY_MENU, "SESSION LOCKED", "****"),
        PIN("SESSION LOCKED", 0, 5, 0, 9),
        PRESS(KEY_DIGIT(7), "SESSION LOCKED", "****"),
        PRESS(H9_KEY_MENU, "SESSION LOCKED", "****"),
    };
    RUN(recover, 1);
    puts("passlock ok");
    return 0;
}
