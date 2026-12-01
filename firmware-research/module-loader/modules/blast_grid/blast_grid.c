/* Adapts the multi-charge and remote trigger mechanics of dkxce's TD-H9 Apps
 * (myapps/bomberman2/src/bomberman2.c) as a turn-based placement puzzle.
 * SPDX-License-Identifier: MIT. See ../LICENSE.dkxce.md. */
#include "app_theme.h"

#ifndef BLAST_GRID_TICK
#define BLAST_GRID_TICK (*(const volatile uint32_t *)0x1D8B0u)
#endif

enum {
    WIDTH = 13, HEIGHT = 9, TILE = 11, BOARD_X = 8, BOARD_Y = 18,
    KEY_0 = 2, KEY_6 = 8, KEY_8 = 10, KEY_STAR = 0x13, KEY_HASH = 0x14,
    RADIUS = 2, ANCHOR_LIMIT = 3, PULSE_TICKS = 32, MOVE_TICKS = 12
};
enum { OPEN, STONE, SHIELD, CRYSTAL };
enum { PLAYING, FAILED, SOLVED };

static const int8_t dx[] = { 1, 0, -1, 0 };
static const int8_t dy[] = { 0, 1, 0, -1 };

static uint8_t tiles[HEIGHT][WIDTH], anchors[HEIGHT][WIDTH], pulse[HEIGHT][WIDTH];
static uint32_t stage_seed, rng, pulse_at;
static uint8_t cursor_x, cursor_y, crystals, available, placed, pulsing, state;

static uint32_t fast_rand(void)
{
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng;
}

static void draw_cell(int x, int y)
{
    unsigned px = BOARD_X + x * TILE, py = BOARD_Y + y * TILE;
    uint8_t tile = tiles[y][x];

    gfx_fill(px, py, TILE, TILE, UI_BG);
    gfx_fill(px + 1, py + 1, 9, 9, 0x10e4);
    if (tile == STONE) {
        gfx_fill(px + 2, py + 2, 7, 7, 0x4208);
        gfx_fill(px + 2, py + 2, 7, 1, UI_DIM);
    } else if (tile == SHIELD) {
        gfx_fill(px + 2, py + 2, 7, 7, 0x6401);
        gfx_fill(px + 3, py + 4, 5, 1, 0xc743);
        gfx_fill(px + 3, py + 6, 5, 1, 0xc743);
    } else if (tile == CRYSTAL) {
        gfx_fill(px + 4, py + 2, 3, 7, UI_HINT);
        gfx_fill(px + 2, py + 4, 7, 3, UI_HINT);
        gfx_fill(px + 5, py + 4, 1, 3, UI_TEXT);
    }
    if (anchors[y][x]) {
        gfx_fill(px + 2, py + 2, 7, 7, 0xba5f);
        gfx_fill(px + 4, py + 4, 3, 3, UI_TEXT);
    }
    if (pulse[y][x]) {
        gfx_fill(px + 2, py + 2, 7, 7, 0xba5f);
        gfx_fill(px + 3, py + 3, 5, 5, UI_TEXT);
    }
    if (x == cursor_x && y == cursor_y) {
        gfx_fill(px, py, TILE, 1, UI_ACCENT);
        gfx_fill(px, py + TILE - 1, TILE, 1, UI_ACCENT);
        gfx_fill(px, py, 1, TILE, UI_ACCENT);
        gfx_fill(px + TILE - 1, py, 1, TILE, UI_ACCENT);
    }
}

static void draw_status(void)
{
    char targets[] = { '0' + crystals, ' ', 'G', 'E', 'M', 'S', 0 };
    char remaining[] = { '0' + available - placed, ' ', 'L', 'E', 'F', 'T', 0 };
    gfx_fill(0, 0, H9_WIDTH, 18, UI_BG);
    gfx_text(4, 2, "BOMBERMAN 2", 11, 1, UI_ACCENT, UI_BG);
    gfx_text(73, 2, targets, 6, 1, UI_HINT, UI_BG);
    gfx_text(119, 2, remaining, 6, 1, 0xba5f, UI_BG);
    gfx_text(4, 10, "CLEAR GEMS       B:EXIT", 23, 1, UI_HINT, UI_BG);
    gfx_fill(0, 117, H9_WIDTH, 11, UI_BG);
    const char *prompt = "2468 0:SET #:FIRE *:RESET";
    uint16_t color = UI_HINT;
    if (state == FAILED) { prompt = "OUT  *:RETRY  B:EXIT"; color = UI_DANGER; }
    else if (state == SOLVED) { prompt = "CLEAR  #:NEXT  B:EXIT"; color = UI_OK; }
    gfx_text(4, 119, prompt, 26, 1, color, UI_BG);
}

/* Each disjoint group can be cleared by a pulse at its center. The two
 * unobstructed paths reach one crystal each within the two-cell radius. */
static void place_group(int x, int y)
{
    int step_x = (fast_rand() & 1u) ? 1 : -1;
    int step_y = (fast_rand() & 1u) ? 1 : -1;
    tiles[y][x] = OPEN;
    tiles[y][x + step_x] = OPEN;
    tiles[y + step_y][x] = OPEN;
    tiles[y][x + step_x * (1 + (int)(fast_rand() & 1u))] = CRYSTAL;
    tiles[y + step_y * (1 + (int)(fast_rand() & 1u))][x] = CRYSTAL;
}

static void prepare_grid(void)
{
    rng = stage_seed;
    for (int y = 0; y < HEIGHT; y++) {
        for (int x = 0; x < WIDTH; x++) {
            unsigned sample = fast_rand() % 100;
            tiles[y][x] = sample < 13 ? STONE : sample < 32 ? SHIELD : OPEN;
            anchors[y][x] = pulse[y][x] = 0;
        }
    }

    int left_x = 2 + fast_rand() % 2;
    int left_y = 2 + fast_rand() % 2;
    int right_x = 9 + fast_rand() % 2;
    int right_y = 2 + fast_rand() % 2;
    place_group(left_x, left_y);
    place_group(right_x, right_y);
    place_group(6, 6);
    cursor_x = WIDTH / 2;
    cursor_y = HEIGHT / 2;
    available = ANCHOR_LIMIT;
    crystals = 6;
    placed = pulsing = 0;
    state = PLAYING;

    for (int y = 0; y < HEIGHT; y++)
        for (int x = 0; x < WIDTH; x++) draw_cell(x, y);
    draw_status();
}

static void move_cursor(unsigned k)
{
    int x = cursor_x, y = cursor_y;
    if (k == H9_KEY_2 || k == H9_KEY_UP) y--;
    else if (k == KEY_8 || k == H9_KEY_DOWN || k == H9_KEY_5) y++;
    else if (k == H9_KEY_4) x--;
    else if (k == KEY_6) x++;
    else return;
    if (x < 0 || x >= WIDTH || y < 0 || y >= HEIGHT) return;
    int old_x = cursor_x, old_y = cursor_y;
    cursor_x = (uint8_t)x;
    cursor_y = (uint8_t)y;
    draw_cell(old_x, old_y);
    draw_cell(x, y);
}

static void toggle_anchor(void)
{
    uint8_t *cell = &anchors[cursor_y][cursor_x];
    if (*cell) {
        *cell = 0;
        placed--;
    } else if (tiles[cursor_y][cursor_x] == OPEN && placed < available) {
        *cell = 1;
        placed++;
    } else {
        return;
    }
    draw_cell(cursor_x, cursor_y);
    draw_status();
}

static void trace_pulse(int x, int y)
{
    pulse[y][x] = 1;
    for (unsigned d = 0; d < 4; d++) {
        int px = x, py = y;
        for (int step = 0; step < RADIUS; step++) {
            px += dx[d];
            py += dy[d];
            if (px < 0 || px >= WIDTH || py < 0 || py >= HEIGHT || tiles[py][px] == STONE) break;
            pulse[py][px] = 1;
            if (tiles[py][px] == SHIELD) break;
        }
    }
}

static void fire_pulses(uint32_t tick)
{
    if (!placed) return;
    available -= placed;
    placed = 0;

    /* Read the same terrain for all anchors in the batch. */
    for (int y = 0; y < HEIGHT; y++)
        for (int x = 0; x < WIDTH; x++)
            if (anchors[y][x]) trace_pulse(x, y);

    for (int y = 0; y < HEIGHT; y++) {
        for (int x = 0; x < WIDTH; x++) {
            if (!pulse[y][x]) continue;
            if (tiles[y][x] == CRYSTAL) crystals--;
            tiles[y][x] = OPEN;
            anchors[y][x] = 0;
            draw_cell(x, y);
        }
    }
    pulse_at = tick;
    pulsing = 1;
    if (!crystals) state = SOLVED;
    else if (!available) state = FAILED;
    draw_status();
}

static void clear_pulses(void)
{
    pulsing = 0;
    for (int y = 0; y < HEIGHT; y++) {
        for (int x = 0; x < WIDTH; x++) {
            if (!pulse[y][x]) continue;
            pulse[y][x] = 0;
            draw_cell(x, y);
        }
    }
}

unsigned module_main(const struct h9_api *api, unsigned self)
{
    (void)api;
    (void)self;
    gfx_fill(0, 0, H9_WIDTH, H9_HEIGHT, UI_BG);
    stage_seed = BLAST_GRID_TICK ^ 0x56e2cba9u;
    if (!stage_seed) stage_seed = 1;
    unsigned stable = h9_key(), previous = stable;
    uint32_t last_move = BLAST_GRID_TICK;
    prepare_grid();

    for (;;) {
        uint32_t tick = BLAST_GRID_TICK;
        unsigned sample = h9_key(), pressed = H9_KEY_NONE;
        if (sample == previous && sample != stable) {
            stable = sample;
            pressed = sample;
        }
        previous = sample;

        if (pressed == H9_KEY_BACK) return 0;
        if (pulsing && tick - pulse_at >= PULSE_TICKS) clear_pulses();
        if (pressed == KEY_STAR) {
            prepare_grid();
        } else if (state == SOLVED && pressed == KEY_HASH) {
            stage_seed = fast_rand();
            prepare_grid();
        } else if (state == PLAYING && !pulsing) {
            if (pressed == KEY_0) toggle_anchor();
            if (pressed == KEY_HASH) fire_pulses(tick);
            if (pressed != H9_KEY_NONE || tick - last_move >= MOVE_TICKS) {
                move_cursor(stable);
                last_move = tick;
            }
        }

        h9_delay(10);
    }
}
