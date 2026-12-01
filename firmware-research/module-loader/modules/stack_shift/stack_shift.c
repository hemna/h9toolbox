/* Bitmask rotation, collision and row compaction adapted from dkxce's
 * TD-H9 Apps. SPDX-License-Identifier: MIT. See ../LICENSE.dkxce.md. */
#include <stdint.h>

#include "gfx.h"
#include "h9mod.h"

#ifndef STACK_TICK
#define STACK_TICK (*(const volatile uint32_t *)0x1D8B0)
#endif

enum { WIDTH = 8, HEIGHT = 13, CELL = 7, PIT_X = 97, PIT_Y = 23, GOAL = 12 };
enum { KEY_TURN = 4, KEY_LEFT = 6, KEY_RIGHT = 8, KEY_DROP = 10, KEY_STAR = 0x13 };
enum { BACKGROUND = 0x0862, RAIL = 0x43d1, SLOT = 0x1927, GUIDE = 0x4a8d,
       TEXT = 0xe73e, ACCENT = 0xfe48 };

/* Domino, elbow, stair, cup and cross. Bits run left to right, top to bottom. */
static const uint16_t pieces[] = { 0x003, 0x00b, 0x199, 0x03d, 0x0ba };
static const uint16_t colors[] = { SLOT, 0xfde8, 0x65f9, 0xf437, 0xb65e, 0x96d0, GUIDE };
enum { PIECE_COUNT = sizeof pieces / sizeof pieces[0], GHOST = PIECE_COUNT + 1 };

static uint8_t board[HEIGHT][WIDTH], shown[HEIGHT][WIDTH];
static uint32_t random_state;
static unsigned charge, active, queued, shown_charge, shown_queue;
static uint16_t mask;
static int block_x, block_y;

static unsigned pick(void)
{
    random_state ^= random_state << 13;
    random_state ^= random_state >> 17;
    random_state ^= random_state << 5;
    return random_state % PIECE_COUNT + 1;
}

static int occupied(uint16_t shape, int x, int y)
{
    return (unsigned)x < 3 && (unsigned)y < 3 && (shape & (1u << (3 * y + x)));
}

static uint16_t rotate(uint16_t shape)
{
    uint16_t result = 0;
    for (int y = 0; y < 3; y++)
        for (int x = 0; x < 3; x++)
            if (occupied(shape, x, y)) result |= 1u << (3 * x + 2 - y);
    while (!(result & 0x049)) result >>= 1;
    while (!(result & 0x007)) result >>= 3;
    return result;
}

static int fits(uint16_t shape, int left, int top)
{
    for (int y = 0; y < 3; y++) {
        for (int x = 0; x < 3; x++) {
            if (!occupied(shape, x, y)) continue;
            int col = left + x, row = top + y;
            if ((unsigned)col >= WIDTH || (unsigned)row >= HEIGHT || board[row][col]) return 0;
        }
    }
    return 1;
}

static void turn(void)
{
    static const int8_t offsets[] = { 0, -1, 1 };
    uint16_t rotated = rotate(mask);
    for (unsigned i = 0; i < sizeof offsets; i++) {
        int col = block_x + offsets[i];
        if (fits(rotated, col, block_y)) {
            block_x = col;
            mask = rotated;
            return;
        }
    }
}

static int landing(void)
{
    int row = block_y;
    while (fits(mask, block_x, row + 1)) row++;
    return row;
}

static int spawn(void)
{
    active = queued;
    queued = pick();
    mask = pieces[active - 1];
    block_x = (WIDTH - 3) / 2;
    block_y = 0;
    return fits(mask, block_x, block_y);
}

static void lock(void)
{
    for (int y = 0; y < 3; y++)
        for (int x = 0; x < 3; x++)
            if (occupied(mask, x, y)) board[block_y + y][block_x + x] = active;
}

static void clear_rows(void)
{
    int dest = HEIGHT - 1;
    for (int src = dest; src >= 0; src--) {
        int x = 0;
        while (x < WIDTH && board[src][x]) x++;
        if (x == WIDTH) continue;
        for (x = 0; x < WIDTH; x++) board[dest][x] = board[src][x];
        dest--;
    }
    unsigned rows = (unsigned)(dest + 1);
    charge += rows * (rows + 1) / 2;
    for (; dest >= 0; dest--)
        for (int x = 0; x < WIDTH; x++) board[dest][x] = 0;
}

static void draw_board(int show_active)
{
    int ghost_row = show_active ? landing() : HEIGHT;
    for (int y = 0; y < HEIGHT; y++) {
        for (int x = 0; x < WIDTH; x++) {
            unsigned value = board[y][x];
            if (show_active && occupied(mask, x - block_x, y - block_y)) value = active;
            else if (occupied(mask, x - block_x, y - ghost_row)) value = GHOST;
            if (shown[y][x] == value) continue;
            shown[y][x] = value;
            unsigned px = PIT_X + x * CELL, py = PIT_Y + y * CELL;
            gfx_fill(px, py, 6, 6, value == GHOST ? SLOT : colors[value]);
            if (value == GHOST) gfx_fill(px + 2, py + 2, 2, 2, GUIDE);
        }
    }
}

static void draw_sidebar(void)
{
    if (shown_charge != charge) {
        shown_charge = charge;
        for (unsigned step = 0; step < GOAL; step++)
            gfx_fill(6 + step * 6, 37, 5, 6, charge > step ? ACCENT : SLOT);
    }
    if (shown_queue != queued) {
        shown_queue = queued;
        for (int y = 0; y < 3; y++)
            for (int x = 0; x < 3; x++)
                gfx_fill(43 + x * 7, 54 + y * 7, 6, 6,
                         occupied(pieces[queued - 1], x, y) ? colors[queued] : SLOT);
    }
}

static void draw_screen(void)
{
    gfx_fill(0, 0, H9_WIDTH, H9_HEIGHT, BACKGROUND);
    gfx_fill(93, 19, 64, 99, RAIL);
    gfx_fill(95, 21, 60, 95, BACKGROUND);
    gfx_text(6, 6, "STACK SHIFT", 11, 1, ACCENT, BACKGROUND);
    gfx_text(6, 25, "CHARGE 12", 9, 1, TEXT, BACKGROUND);
    gfx_text(6, 54, "NEXT", 4, 1, TEXT, BACKGROUND);
    gfx_text(6, 81, "4/6 SHIFT", 9, 1, TEXT, BACKGROUND);
    gfx_text(6, 92, "2 TURN", 6, 1, TEXT, BACKGROUND);
    gfx_text(6, 103, "8 DROP", 6, 1, TEXT, BACKGROUND);
    gfx_text(6, 118, "* PAUSE  BACK EXIT", 18, 1, TEXT, BACKGROUND);
}

unsigned module_main(const struct h9_api *api, unsigned self)
{
    (void)api;
    (void)self;
    random_state = STACK_TICK ^ 0x63d5fc41u;
    if (!random_state) random_state = 1;
    queued = pick();
    spawn();
    shown_charge = GOAL + 1;
    shown_queue = 0;
    for (int y = 0; y < HEIGHT; y++)
        for (int x = 0; x < WIDTH; x++) shown[y][x] = 0xff;
    draw_screen();
    draw_sidebar();
    draw_board(1);

    uint32_t last_drop = STACK_TICK;
    unsigned previous = h9_key(), stable = previous;
    int paused = 0, finished = 0;
    for (;;) {
        unsigned sample = h9_key(), key = H9_KEY_NONE;
        if (sample == previous && sample != stable) stable = key = sample;
        previous = sample;
        if (key == H9_KEY_BACK) return 0;

        uint32_t now = STACK_TICK;
        if (!finished && key == KEY_STAR) {
            paused = !paused;
            gfx_text(6, 69, paused ? "PAUSED" : "      ", 6, 1, ACCENT, BACKGROUND);
            last_drop = now;
        }
        if (paused || finished) {
            h9_delay(2);
            continue;
        }

        if (key == KEY_LEFT && fits(mask, block_x - 1, block_y)) block_x--;
        if (key == KEY_RIGHT && fits(mask, block_x + 1, block_y)) block_x++;
        if (key == KEY_TURN) turn();
        if (key == KEY_DROP || now - last_drop >= 62 - charge * 3) {
            last_drop = now;
            if (key == KEY_DROP) block_y = landing();
            if (fits(mask, block_x, block_y + 1)) block_y++;
            else {
                lock();
                clear_rows();
                finished = charge >= GOAL || !spawn();
                if (finished)
                    gfx_text(6, 69, charge >= GOAL ? "CHARGED" : "PIT FULL", 8, 1, ACCENT, BACKGROUND);
                draw_sidebar();
            }
        }
        if (key != H9_KEY_NONE || now == last_drop) draw_board(!finished);
        h9_delay(2);
    }
}
