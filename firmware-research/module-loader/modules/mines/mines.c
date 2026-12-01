/* Adapted from dkxce's TD-H9 Apps (myapps/mineswiper/src/mineswiper.c).
 * SPDX-License-Identifier: MIT. See ../LICENSE.dkxce.md. */
#include <stdint.h>
#include "app_theme.h"

#define TICK (*(const volatile uint32_t *)0x1D8B0)

/* TD-H9 key codes */
enum {
    KEY_0    = 2,
    KEY_2    = 4,
    KEY_4    = 6,
    KEY_5    = 7,
    KEY_6    = 8,
    KEY_8    = 10,
    KEY_BACK = 15,
    KEY_STAR = 0x13,
    KEY_HASH = 0x14
};

/* 15 x 11 cells, 10 x 10 pixels each (150 x 110 px) */
#define GRID_W    15
#define GRID_H    11
#define CELL_SZ   10
#define OFF_X     5
#define OFF_Y     18
#define MINES_CNT 22

/* Cell flags */
#define F_MINE    0x10 /* Mine in this cell */
#define F_OPEN    0x20 /* Cell revealed */
#define F_FLAG    0x40 /* Flag placed */
#define MASK_NUM  0x0F /* Adjacent mines (0–8) */

/* RGB565 colors */
#define COL_CLOSED 0x8410 /* Gray unrevealed tile */
#define COL_LIGHT  0xC618 /* Tile highlight */
#define COL_OPEN   0x2104 /* Dark gray revealed cell */
#define COL_CURSOR 0xFFE0 /* Yellow cursor outline */

/* Classic colors for digits 1–8 */
static const uint16_t NUM_COLORS[9] = {
    0x0000, /* 0 */
    0x07FF, /* 1: cyan */
    0x07E0, /* 2: green */
    0xF800, /* 3: red */
    0x001F, /* 4: blue */
    0x8000, /* 5: dark red */
    0x07E0, /* 6: turquoise */
    0xF81F, /* 7: magenta */
    0xFFFF  /* 8: white */
};

static uint8_t grid[GRID_H][GRID_W];
static int8_t cx, cy;
static uint8_t first_move;
static uint8_t game_over;
static uint8_t victory;
static int16_t flags_left;
static uint16_t opened_cnt;
static uint32_t rng_state;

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

static uint32_t fast_rand(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}

static void num_to_str(char *d, int32_t v)
{
    char t[12];
    unsigned n = 0;
    if (v < 0) { *d++ = '-'; v = -v; }
    do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v && n < 10);
    while (n) *d++ = t[--n];
    *d = 0;
}

static void draw_hud(void)
{
    char buf[12];
    gfx_fill(66, 1, 24, 8, UI_BG);
    num_to_str(buf, flags_left);
    gfx_text(66, 1, buf, 4, 1, UI_TEXT, UI_BG);
}

/* Draw one cell, including the cursor if selected */
static void draw_cell(int8_t x, int8_t y)
{
    int sx = OFF_X + x * CELL_SZ;
    int sy = OFF_Y + y * CELL_SZ;
    uint8_t cell = grid[y][x];

    if (cell & F_OPEN) {
        gfx_fill(sx, sy, CELL_SZ - 1, CELL_SZ - 1, COL_OPEN);
        if (cell & F_MINE) {
            /* Revealed or detonated mine */
            gfx_fill(sx + 2, sy + 2, 5, 5, GFX_RED);
            gfx_fill(sx + 4, sy + 1, 1, 7, GFX_WHITE);
            gfx_fill(sx + 1, sy + 4, 7, 1, GFX_WHITE);
        } else {
            uint8_t num = cell & MASK_NUM;
            if (num > 0) {
                char s[2] = { (char)('0' + num), 0 };
                gfx_text(sx + 2, sy + 1, s, 1, 1, NUM_COLORS[num], COL_OPEN);
            }
        }
    } else {
        /* Raised unrevealed tile */
        gfx_fill(sx, sy, CELL_SZ - 1, CELL_SZ - 1, COL_CLOSED);
        gfx_fill(sx, sy, CELL_SZ - 1, 1, COL_LIGHT);
        gfx_fill(sx, sy, 1, CELL_SZ - 1, COL_LIGHT);

        if (cell & F_FLAG) {
            /* Red flag and pole */
            gfx_fill(sx + 3, sy + 2, 1, 6, GFX_WHITE);
            gfx_fill(sx + 4, sy + 2, 3, 3, GFX_RED);
        }
    }

    /* Outline for the active cursor */
    if (x == cx && y == cy) {
        gfx_fill(sx, sy, CELL_SZ - 1, 1, COL_CURSOR);
        gfx_fill(sx, sy + CELL_SZ - 2, CELL_SZ - 1, 1, COL_CURSOR);
        gfx_fill(sx, sy, 1, CELL_SZ - 1, COL_CURSOR);
        gfx_fill(sx + CELL_SZ - 2, sy, 1, CELL_SZ - 1, COL_CURSOR);
    }
}

/* Place mines after the first move for a safe start */
static void place_mines(int8_t safe_x, int8_t safe_y)
{
    int placed = 0;
    while (placed < MINES_CNT) {
        int8_t mx = (int8_t)(fast_rand() % GRID_W);
        int8_t my = (int8_t)(fast_rand() % GRID_H);

        /* Keep mines out of the 3 x 3 area around the first move */
        if (mx >= safe_x - 1 && mx <= safe_x + 1 &&
            my >= safe_y - 1 && my <= safe_y + 1) continue;

        if (!(grid[my][mx] & F_MINE)) {
            grid[my][mx] |= F_MINE;
            placed++;
        }
    }

    /* Count the mines adjacent to each cell */
    for (int y = 0; y < GRID_H; y++) {
        for (int x = 0; x < GRID_W; x++) {
            if (grid[y][x] & F_MINE) continue;
            uint8_t cnt = 0;
            for (int dy = -1; dy <= 1; dy++) {
                for (int dx = -1; dx <= 1; dx++) {
                    int nx = x + dx, ny = y + dy;
                    if (nx >= 0 && nx < GRID_W && ny >= 0 && ny < GRID_H) {
                        if (grid[ny][nx] & F_MINE) cnt++;
                    }
                }
            }
            grid[y][x] |= cnt;
        }
    }
}

/* Flood-fill empty cells. Keep the queue in static storage to conserve task stack space. */
static uint8_t rev_stack[2 * GRID_W * GRID_H];
static void reveal_cell(int8_t start_x, int8_t start_y)
{
    uint8_t *stack_x = rev_stack;
    uint8_t *stack_y = rev_stack + GRID_W * GRID_H;
    int sp = 0;

    stack_x[sp] = (uint8_t)start_x;
    stack_y[sp] = (uint8_t)start_y;
    grid[start_y][start_x] |= F_OPEN;
    sp++;

    while (sp > 0) {
        sp--;
        int8_t x = (int8_t)stack_x[sp];
        int8_t y = (int8_t)stack_y[sp];

        opened_cnt++;
        draw_cell(x, y);

        /* When no mines are adjacent, queue unrevealed neighbors */
        if ((grid[y][x] & MASK_NUM) == 0 && !(grid[y][x] & F_MINE)) {
            for (int dy = -1; dy <= 1; dy++) {
                for (int dx = -1; dx <= 1; dx++) {
                    int8_t nx = x + (int8_t)dx;
                    int8_t ny = y + (int8_t)dy;
                    if (nx >= 0 && nx < GRID_W && ny >= 0 && ny < GRID_H) {
                        if (!(grid[ny][nx] & (F_OPEN | F_FLAG | F_MINE))) {
                            /* Mark on enqueue so each cell uses at most one slot. */
                            grid[ny][nx] |= F_OPEN;
                            stack_x[sp] = (uint8_t)nx;
                            stack_y[sp] = (uint8_t)ny;
                            sp++;
                        }
                    }
                }
            }
        }
    }
}

/* Initialize a new game */
static void new_game(void)
{
    for (int y = 0; y < GRID_H; y++) {
        for (int x = 0; x < GRID_W; x++) {
            grid[y][x] = 0;
        }
    }
    cx = GRID_W / 2;
    cy = GRID_H / 2;
    first_move = 1;
    game_over = 0;
    victory = 0;
    flags_left = MINES_CNT;
    opened_cnt = 0;

    for (int y = 0; y < GRID_H; y++) {
        for (int x = 0; x < GRID_W; x++) {
            draw_cell((int8_t)x, (int8_t)y);
        }
    }
    draw_hud();
}

unsigned module_main(const struct h9_api *api, unsigned self)
{
    (void)api;
    (void)self;

    gfx_fill(0, 0, H9_WIDTH, H9_HEIGHT, GFX_BLACK);

    /* Controls at the top of the screen */
    gfx_text(2,   1, "MINESWIPER", 10, 1, UI_ACCENT, UI_BG);
    gfx_text(100, 1, "2468:MOVE",   9, 1, UI_HINT,   UI_BG);
    gfx_text(2,   9, "0:OPEN",    6, 1, UI_HINT,   UI_BG);
    gfx_text(42,  9, "*:FLAG",    6, 1, UI_HINT,   UI_BG);
    gfx_text(82,  9, "#:NEW",     5, 1, UI_HINT,   UI_BG);
    gfx_text(120, 9, "B:EXIT",    6, 1, UI_HINT,   UI_BG);

    rng_state = TICK ^ 0x5AFE1234u;
    if (!rng_state) rng_state = 999;
    key_last = key_seen = h9_key();

    new_game();

    for (;;) {
        unsigned k = poll_key();

        /* Back exits to Toolbox */
        if (k == KEY_BACK) return 0;

        /* # restarts at any time */
        if (k == KEY_HASH) {
            gfx_fill(34, 56, 92, 16, GFX_BLACK);
            new_game();
            continue;
        }

        if (!game_over && !victory && k != 0) {
            int8_t old_x = cx, old_y = cy;

            /* Move the cursor */
            if (k == KEY_2 && cy > 0)                 cy--;
            else if ((k == KEY_8 || k == KEY_5) && cy < GRID_H - 1) cy++;
            else if (k == KEY_4 && cx > 0)            cx--;
            else if (k == KEY_6 && cx < GRID_W - 1)   cx++;

            if (cx != old_x || cy != old_y) {
                draw_cell(old_x, old_y);
                draw_cell(cx, cy);
            }

            /* * sets or clears a flag */
            if (k == KEY_STAR && !(grid[cy][cx] & F_OPEN)) {
                if (grid[cy][cx] & F_FLAG) {
                    grid[cy][cx] &= (uint8_t)~F_FLAG;
                    flags_left++;
                } else {
                    grid[cy][cx] |= F_FLAG;
                    flags_left--;
                }
                draw_cell(cx, cy);
                draw_hud();
            }

            /* 0 reveals a cell */
            if (k == KEY_0 && !(grid[cy][cx] & (F_OPEN | F_FLAG))) {
                if (first_move) {
                    first_move = 0;
                    place_mines(cx, cy);
                }

                if (grid[cy][cx] & F_MINE) {
                    /* Reveal all mines after a detonation */
                    game_over = 1;
                    for (int y = 0; y < GRID_H; y++) {
                        for (int x = 0; x < GRID_W; x++) {
                            if (grid[y][x] & F_MINE) {
                                grid[y][x] |= F_OPEN;
                                draw_cell((int8_t)x, (int8_t)y);
                            }
                        }
                    }
                    gfx_fill(36, 56, 88, 16, GFX_BLACK);
                    gfx_text(44, 60, "BOOM! #:NEW", 11, 1, GFX_RED, GFX_BLACK);
                } else {
                    reveal_cell(cx, cy);
                    /* Win when every safe cell is revealed */
                    if (opened_cnt == (GRID_W * GRID_H - MINES_CNT)) {
                        victory = 1;
                        gfx_fill(36, 56, 88, 16, GFX_BLACK);
                        gfx_text(46, 60, "WIN! #:NEW", 10, 1, 0x07E0, GFX_BLACK);
                    }
                }
            }
        }

        h9_delay(10);
    }
}
