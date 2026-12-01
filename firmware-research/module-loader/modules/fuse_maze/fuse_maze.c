/* Adapts the timed charge and grid clearing mechanics of dkxce's TD-H9 Apps
 * (myapps/bomberman/src/bomberman.c) with a new board, goals and graphics.
 * SPDX-License-Identifier: MIT. See ../LICENSE.dkxce.md. */
#include "app_theme.h"

#ifndef FUSE_MAZE_TICK
#define FUSE_MAZE_TICK (*(const volatile uint32_t *)0x1D8B0u)
#endif

enum {
    WIDTH = 15, HEIGHT = 9, TILE = 10, BOARD_X = 5, BOARD_Y = 20,
    KEY_0 = 2, KEY_6 = 8, KEY_8 = 10, KEY_STAR = 0x13, KEY_HASH = 0x14,
    FUSE_TICKS = 140, FLASH_TICKS = 24, MOVE_TICKS = 13, PATROL_TICKS = 32
};
enum { FLOOR, WALL, FOAM, COVERED_CORE, CORE, EXIT };
enum { RUNNING, LOST, CLEARED };

struct position { int8_t x, y; };
struct patrol { struct position cell; int8_t dx; };

static uint8_t field[HEIGHT][WIDTH], dirty[HEIGHT][WIDTH], flash[HEIGHT][WIDTH];
static struct position player, charge;
static struct patrol patrols[2];
static uint32_t level_seed, rng, charge_at, flash_at, last_move, last_patrol;
static uint8_t charge_active, flash_active, cores, state, level;

static const int8_t dx[] = { 1, 0, -1, 0 };
static const int8_t dy[] = { 0, 1, 0, -1 };

static uint32_t fast_rand(void)
{
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng;
}

static int same(struct position a, struct position b)
{
    return a.x == b.x && a.y == b.y;
}

static int blocked(struct position p)
{
    uint8_t tile = field[p.y][p.x];
    return tile == WALL || tile == FOAM || tile == COVERED_CORE;
}

static void mark(struct position p)
{
    dirty[p.y][p.x] = 1;
}

static void draw_cell(int x, int y)
{
    unsigned px = BOARD_X + x * TILE, py = BOARD_Y + y * TILE;
    struct position p = { x, y };
    uint8_t tile = field[y][x];

    gfx_fill(px, py, TILE, TILE, 0x10a4);
    if (tile == WALL) {
        gfx_fill(px + 1, py + 1, 8, 8, 0x3290);
        gfx_fill(px + 2, py + 2, 6, 1, 0x6c36);
    }
    if (tile == FOAM || tile == COVERED_CORE) {
        gfx_fill(px + 1, py + 1, 8, 8, 0x7864);
        gfx_fill(px + 2, py + 2, 6, 2, 0xcb0a);
        gfx_fill(px + 3, py + 6, 5, 1, 0xcb0a);
    }
    if (tile == COVERED_CORE || tile == CORE) {
        gfx_fill(px + 3, py + 3, 4, 4, UI_HINT);
        gfx_fill(px + 4, py + 4, 2, 2, UI_TEXT);
    }
    if (tile == EXIT) {
        gfx_fill(px + 1, py + 1, 8, 8, cores == 2 ? UI_OK : UI_RULE);
        gfx_fill(px + 3, py + 3, 4, 6, UI_BG);
    }
    if (charge_active && same(charge, p)) {
        gfx_fill(px + 2, py + 3, 6, 4, 0xfaa0);
        gfx_fill(px + 4, py + 2, 2, 6, 0xfaa0);
    }
    if (flash[y][x]) {
        gfx_fill(px + 1, py + 3, 8, 4, 0xfaa0);
        gfx_fill(px + 3, py + 1, 4, 8, UI_ACCENT);
    }
    for (unsigned i = 0; i < 2; i++) {
        if (same(patrols[i].cell, p)) {
            gfx_fill(px + 1, py + 3, 8, 4, 0xf87f);
            gfx_fill(px + 4, py + 4, 2, 2, UI_BG);
        }
    }
    if (same(player, p)) {
        gfx_fill(px + 2, py + 2, 6, 6, UI_ACCENT);
        gfx_fill(px + 3, py + 3, 4, 2, UI_BG);
    }
}

static void draw_dirty(void)
{
    for (int y = 0; y < HEIGHT; y++) {
        for (int x = 0; x < WIDTH; x++) {
            if (!dirty[y][x]) continue;
            dirty[y][x] = 0;
            draw_cell(x, y);
        }
    }
}

static void draw_status(int paused)
{
    char stage[] = { 'L', '0' + level / 10, '0' + level % 10, 0 };
    char count[] = { 'C', 'O', 'R', 'E', 'S', ' ', '0' + cores, '/', '2', 0 };
    gfx_fill(0, 0, H9_WIDTH, 18, UI_BG);
    gfx_text(5, 2, "FUSE MAZE", 9, 1, UI_ACCENT, UI_BG);
    gfx_text(72, 2, count, 9, 1, UI_TEXT, UI_BG);
    gfx_text(137, 2, stage, 3, 1, UI_DIM, UI_BG);
    gfx_text(5, 10, "REVEAL CORES, THEN EXIT", 23, 1, UI_HINT, UI_BG);
    gfx_fill(0, 111, H9_WIDTH, 17, UI_BG);
    const char *status = "2468 0:FUSE *:PAUSE B:X";
    uint16_t color = UI_HINT;
    if (state == LOST) { status = "OUT  #:RETRY   B:EXIT"; color = UI_DANGER; }
    else if (state == CLEARED) { status = "CLEAR  #:NEXT  B:EXIT"; color = UI_OK; }
    else if (paused) { status = "PAUSED  *:PLAY  B:EXIT"; color = UI_ACCENT; }
    gfx_text(5, 115, status, 25, 1, color, UI_BG);
}

static void prepare_level(uint32_t elapsed)
{
    rng = level_seed;
    for (int y = 0; y < HEIGHT; y++) {
        for (int x = 0; x < WIDTH; x++) {
            uint8_t tile = FLOOR;
            if (!x || x == WIDTH - 1 || !y || y == HEIGHT - 1 || (x % 3 == 0 && y % 3 == 0))
                tile = WALL;
            else if ((x >= 4 || y >= 4) && fast_rand() % 100 < 33 + level / 4u)
                tile = FOAM;
            field[y][x] = tile;
            dirty[y][x] = 1;
            flash[y][x] = 0;
        }
    }

    /* Isolated columns leave connected corridors once the foam is cleared. */
    static const uint8_t core_rows[] = { 1, 2, 4, 5 };
    int core_y = core_rows[fast_rand() % 4u];
    field[core_y][5 + fast_rand() % 4u] = COVERED_CORE;
    field[7][8 + fast_rand() % 3u] = COVERED_CORE;
    for (int x = 10; x <= 13; x++) field[2][x] = FLOOR;
    for (int x = 11; x < 13; x++) field[7][x] = FLOOR;
    field[7][13] = EXIT;

    player = (struct position){ 1, 1 };
    patrols[0] = (struct patrol){ { 12, 2 }, -1 };
    patrols[1] = (struct patrol){ { 11, 7 }, 1 };
    cores = charge_active = flash_active = 0;
    state = RUNNING;
    last_move = last_patrol = elapsed;
    draw_status(0);
}

static void apply_flash(struct position p)
{
    uint8_t tile = field[p.y][p.x];
    flash[p.y][p.x] = 1;
    if (tile == FOAM) field[p.y][p.x] = FLOOR;
    else if (tile == COVERED_CORE) field[p.y][p.x] = CORE;
    mark(p);
}

static void detonate(uint32_t elapsed)
{
    charge_active = 0;
    flash_active = 1;
    flash_at = elapsed;
    apply_flash(charge);
    for (unsigned d = 0; d < 4; d++) {
        struct position p = charge;
        for (int step = 0; step < 2; step++) {
            p.x += dx[d];
            p.y += dy[d];
            if (field[p.y][p.x] == WALL) break;
            int stop = blocked(p);
            apply_flash(p);
            if (stop) break;
        }
    }
}

static void clear_flash(void)
{
    flash_active = 0;
    for (int y = 0; y < HEIGHT; y++)
        for (int x = 0; x < WIDTH; x++)
            if (flash[y][x]) {
                flash[y][x] = 0;
                dirty[y][x] = 1;
            }
}

static void move_player(unsigned key)
{
    struct position next = player;
    if (key == H9_KEY_2 || key == H9_KEY_UP) next.y--;
    else if (key == KEY_8 || key == H9_KEY_DOWN || key == H9_KEY_5) next.y++;
    else if (key == H9_KEY_4) next.x--;
    else if (key == KEY_6) next.x++;
    else return;

    if (blocked(next) || (charge_active && same(next, charge))) return;
    mark(player);
    player = next;
    mark(player);
    if (field[player.y][player.x] == CORE) {
        field[player.y][player.x] = FLOOR;
        cores++;
        if (cores == 2) dirty[7][13] = 1;
        draw_status(0);
    }
}

static void move_patrols(void)
{
    for (unsigned i = 0; i < 2; i++) {
        struct patrol *patrol = &patrols[i];
        struct position next = patrol->cell;
        next.x += patrol->dx;
        if (blocked(next) || field[next.y][next.x] == EXIT ||
            (charge_active && same(next, charge))) {
            patrol->dx = -patrol->dx;
        } else {
            mark(patrol->cell);
            patrol->cell = next;
            mark(next);
        }
    }
}

unsigned module_main(const struct h9_api *api, unsigned self)
{
    (void)api;
    (void)self;
    gfx_fill(0, 0, H9_WIDTH, H9_HEIGHT, UI_BG);
    level_seed = FUSE_MAZE_TICK ^ 0xc273429du;
    if (!level_seed) level_seed = 1;
    level = 1;
    uint32_t elapsed = 0, previous_tick = FUSE_MAZE_TICK;
    int paused = 0;
    unsigned stable = h9_key(), previous_key = stable;
    prepare_level(elapsed);

    for (;;) {
        uint32_t tick = FUSE_MAZE_TICK;
        if (!paused && state == RUNNING) elapsed += tick - previous_tick;
        previous_tick = tick;
        unsigned sample = h9_key(), pressed = H9_KEY_NONE;
        if (sample == previous_key && sample != stable) {
            stable = sample;
            pressed = sample;
        }
        previous_key = sample;

        if (pressed == H9_KEY_BACK) return 0;
        if (state != RUNNING) {
            if (pressed == KEY_HASH) {
                if (state == CLEARED) {
                    if (level < 99) level++;
                    level_seed = fast_rand();
                }
                prepare_level(elapsed);
            }
        } else if (pressed == KEY_STAR) {
            paused = !paused;
            draw_status(paused);
        } else if (!paused) {
            if (charge_active && elapsed - charge_at >= FUSE_TICKS) detonate(elapsed);
            if (flash_active && elapsed - flash_at >= FLASH_TICKS) clear_flash();
            if (pressed == KEY_0 && !charge_active && !flash_active) {
                charge = player;
                charge_active = 1;
                charge_at = elapsed;
                mark(charge);
            }
            if (pressed != H9_KEY_NONE || elapsed - last_move >= MOVE_TICKS) {
                move_player(stable);
                last_move = elapsed;
            }
            if (elapsed - last_patrol >= PATROL_TICKS) {
                move_patrols();
                last_patrol = elapsed;
            }
            if (flash[player.y][player.x] ||
                same(player, patrols[0].cell) || same(player, patrols[1].cell))
                state = LOST;
            else if (cores == 2 && field[player.y][player.x] == EXIT)
                state = CLEARED;
            if (state != RUNNING) draw_status(0);
        }
        draw_dirty();
        h9_delay(10);
    }
}
