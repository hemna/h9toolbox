/* Adapted from dkxce's TD-H9 Apps (myapps/snake/src/snake.c).
 * SPDX-License-Identifier: MIT. See ../LICENSE.dkxce.md. */
#include <stdint.h>
#include "app_theme.h"

#define TICK (*(const volatile uint32_t *)0x1D8B0)

/* TD-H9 key codes */
enum {
    KEY_2    = 4,
    KEY_4    = 6,
    KEY_5    = 7,
    KEY_6    = 8,
    KEY_8    = 10,
    KEY_BACK = 15,
    KEY_STAR = 0x13
};

/* 26 x 19 cells, 6 x 6 pixels each (156 x 114 px) */
#define GRID_W  26
#define GRID_H  19
#define CELL_SZ 6
#define OFF_X   2
#define OFF_Y   12
#define MAX_LEN (GRID_W * GRID_H)

/* Directions: 0 up, 1 right, 2 down, 3 left */
enum { DIR_UP = 0, DIR_RIGHT = 1, DIR_DOWN = 2, DIR_LEFT = 3 };

/* RGB565 colors */
#define COL_HEAD 0xFFE0 /* Yellow head */
#define COL_BODY 0x07E0 /* Green body */
#define COL_FOOD 0xF800 /* Red apple */
#define COL_WALL 0x5C1F /* Blue-violet frame */

static uint8_t sx[MAX_LEN];
static uint8_t sy[MAX_LEN];
static uint8_t occupied[GRID_H][GRID_W];
static uint16_t length;
static uint8_t dir, next_dir;
static uint8_t fx, fy;
static uint32_t score;
static uint32_t rng_state;

static uint32_t fast_rand(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}

/* Debounce keypad input and reset on release */
static unsigned key_last = 0, key_seen = 0;
static unsigned poll_key(void)
{
    unsigned k = h9_key();
    if (k != key_last) { key_last = k; return 0; }
    if (k == key_seen) return 0;
    if (k == H9_KEY_NONE) { key_seen = H9_KEY_NONE; return 0; }
    key_seen = k;
    return k;
}

static void num_to_str(char *d, uint32_t v)
{
    char t[10];
    unsigned n = 0;
    do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v && n < 10);
    while (n) *d++ = t[--n];
    *d = 0;
}

static void draw_cell(uint8_t gx, uint8_t gy, uint16_t color)
{
    gfx_fill(OFF_X + gx * CELL_SZ, OFF_Y + gy * CELL_SZ, CELL_SZ - 1, CELL_SZ - 1, color);
}

static void draw_hud(void)
{
    char buf[12];
    gfx_fill(38, 2, 24, 8, GFX_BLACK);
    num_to_str(buf, score);
    gfx_text(38, 2, buf, 4, 1, GFX_WHITE, GFX_BLACK);
}

/* Spawn food on an empty cell */
static void spawn_food(void)
{
    unsigned free_cell = fast_rand() % (MAX_LEN - length);
    for (uint8_t y = 0; y < GRID_H; y++) {
        for (uint8_t x = 0; x < GRID_W; x++) {
            if (occupied[y][x]) continue;
            if (free_cell == 0) {
                fx = x;
                fy = y;
                draw_cell(fx, fy, COL_FOOD);
                return;
            }
            free_cell--;
        }
    }
}

unsigned module_main(const struct h9_api *api, unsigned self)
{
    (void)api;
    (void)self;

    gfx_fill(0, 0, H9_WIDTH, H9_HEIGHT, GFX_BLACK);

    /* Playfield frame */
    gfx_fill(OFF_X - 2, OFF_Y - 2, H9_WIDTH, 2, COL_WALL);
    gfx_fill(OFF_X - 2, OFF_Y + GRID_H * CELL_SZ, H9_WIDTH, 2, COL_WALL);
    gfx_fill(OFF_X - 2, OFF_Y, 2, GRID_H * CELL_SZ, COL_WALL);
    gfx_fill(OFF_X + GRID_W * CELL_SZ, OFF_Y, 2, GRID_H * CELL_SZ, COL_WALL);

    /* Top panel */
    gfx_text(2,   2, "SNAKE",   5, 1, UI_ACCENT, UI_BG);
    gfx_text(66,  2, "2468",    4, 1, UI_HINT,   UI_BG);
    gfx_text(94,  2, "*:PAUSE", 7, 1, UI_HINT,   UI_BG);
    gfx_text(140, 2, "B:X",     3, 1, UI_HINT,   UI_BG);

    rng_state = TICK ^ 0x12345678u;
    if (!rng_state) rng_state = 42;

    /* Start with four segments in the center */
    length = 4;
    dir = next_dir = DIR_RIGHT;
    score = 0;
    for (uint16_t i = 0; i < length; i++) {
        sx[i] = (uint8_t)(10 - i);
        sy[i] = 9;
        occupied[sy[i]][sx[i]] = 1;
        draw_cell(sx[i], sy[i], i == 0 ? COL_HEAD : COL_BODY);
    }

    draw_hud();
    spawn_food();

    uint32_t last_step = TICK;
    key_last = key_seen = h9_key();

    for (;;) {
        uint32_t now = TICK;
        unsigned k = poll_key();

        /* Back exits to Toolbox */
        if (k == KEY_BACK) {
            return 0;
        }

        /* * pauses the game */
        if (k == KEY_STAR) {
            gfx_text(94, 2, "PAUSED ", 7, 1, UI_ACCENT, UI_BG);
            gfx_wait_release();
            for (;;) {
                unsigned pk = poll_key();
                if (pk == KEY_STAR) break;
                if (pk == KEY_BACK) return 0;
                h9_delay(10);
            }
            gfx_wait_release();
            gfx_text(94, 2, "*:PAUSE", 7, 1, UI_HINT, UI_BG);
            last_step = TICK;
            continue;
        }

        /* Apply turns immediately and prevent a 180-degree reversal */
        if (k == KEY_2 && dir != DIR_DOWN)  next_dir = DIR_UP;
        if ((k == KEY_8 || k == KEY_5) && dir != DIR_UP) next_dir = DIR_DOWN;
        if (k == KEY_4 && dir != DIR_RIGHT) next_dir = DIR_LEFT;
        if (k == KEY_6 && dir != DIR_LEFT)  next_dir = DIR_RIGHT;

        /* The step interval falls from 180 ms to 60 ms as the snake grows */
        uint32_t speed = (score < 1200) ? (18u - score / 100u) : 6u;

        if ((now - last_step) >= speed) {
            last_step = now;
            dir = next_dir;

            int8_t nx = (int8_t)sx[0];
            int8_t ny = (int8_t)sy[0];
            if (dir == DIR_UP)    ny--;
            if (dir == DIR_DOWN)  ny++;
            if (dir == DIR_LEFT)  nx--;
            if (dir == DIR_RIGHT) nx++;

            uint8_t tail_x = sx[length - 1], tail_y = sy[length - 1];
            int eating = nx == fx && ny == fy;
            /* The tail vacates its cell on a move without growth. */
            int crash = nx < 0 || nx >= GRID_W || ny < 0 || ny >= GRID_H ||
                        (occupied[ny][nx] && (eating || nx != tail_x || ny != tail_y));

            if (crash) {
                gfx_text(53, 60, "GAME OVER", 9, 1, GFX_RED, GFX_BLACK);
                gfx_wait_key();
                return 0;
            }

            /* Repaint the old head as part of the body */
            draw_cell(sx[0], sy[0], COL_BODY);

            if (eating) {
                length++;
            } else {
                occupied[tail_y][tail_x] = 0;
                draw_cell(tail_x, tail_y, GFX_BLACK);
            }

            /* Shift the body segments */
            for (uint16_t i = length - 1; i > 0; i--) {
                sx[i] = sx[i - 1];
                sy[i] = sy[i - 1];
            }
            sx[0] = (uint8_t)nx;
            sy[0] = (uint8_t)ny;
            occupied[ny][nx] = 1;
            draw_cell(sx[0], sy[0], COL_HEAD);

            if (eating) {
                score += 10;
                draw_hud();
                if (length == MAX_LEN) {
                    gfx_text(56, 60, "YOU WIN!", 8, 1, GFX_GREEN, GFX_BLACK);
                    gfx_wait_key();
                    return 0;
                }
                spawn_food();
            }
        }

        h9_delay(10);
    }
}
