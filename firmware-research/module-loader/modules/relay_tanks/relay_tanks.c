/* An original relay-capture game inspired by dkxce's TD-H9 Apps tank module.
 * The xorshift PRNG is adapted from that module. See ../LICENSE.dkxce.md. */
#include "app_theme.h"

#ifndef RELAY_TICK
#define RELAY_TICK (*(const volatile uint32_t *)0x1D8B0u)
#endif

enum { COLS = 19, ROWS = 12, SIDE = 8, LEFT = 4, TOP = 15 };
enum { CELLS = COLS * ROWS, NO_CELL = 255, DRONES = 3, STAGES = 3 };
enum { OPEN, WALL, RELAY, EXIT };
enum { NORTH, EAST, SOUTH, WEST };
enum { KEY_6 = 8, KEY_8 = 10 };
enum { FIELD = 0x10a6, STEEL = 0x42ed, DRONE_INK = 0xfb68 };

static uint8_t terrain[CELLS], dirty[CELLS], drones[DRONES];
static uint8_t rover, shot, facing, shot_direction, relays, hull;
static uint32_t rng;

static uint32_t next_random(void)
{
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return rng;
}

static unsigned step(unsigned position, unsigned direction)
{
    if (position >= CELLS) return NO_CELL;
    switch (direction) {
    case NORTH: return position >= COLS ? position - COLS : NO_CELL;
    case EAST: return position % COLS < COLS - 1 ? position + 1 : NO_CELL;
    case SOUTH: return position < CELLS - COLS ? position + COLS : NO_CELL;
    default: return position % COLS ? position - 1 : NO_CELL;
    }
}

static int passable(unsigned position)
{
    return position < CELLS && terrain[position] != WALL;
}

static void move(uint8_t *piece, unsigned destination)
{
    if (*piece < CELLS) dirty[*piece] = 1;
    *piece = (uint8_t)destination;
    if (destination < CELLS) dirty[destination] = 1;
}

static int drone_at(unsigned position)
{
    for (unsigned i = 0; i < DRONES; ++i)
        if (drones[i] == position) return (int)i;
    return -1;
}

static void draw_cell(unsigned position)
{
    unsigned x = LEFT + position % COLS * SIDE;
    unsigned y = TOP + position / COLS * SIDE;
    unsigned tile = terrain[position];
    gfx_fill(x, y, SIDE, SIDE, tile == WALL ? STEEL : FIELD);
    if (tile == WALL) {
        gfx_fill(x + 1, y + 3, 6, 2, UI_DIM);
    } else if (tile == RELAY) {
        gfx_fill(x + 3, y + 1, 2, 6, UI_ACCENT);
        gfx_fill(x + 1, y + 3, 6, 2, UI_ACCENT);
    } else if (tile == EXIT) {
        uint16_t color = relays ? UI_DIM : UI_OK;
        gfx_fill(x + 1, y + 1, 6, 6, color);
        gfx_fill(x + 3, y + 3, 2, 2, FIELD);
    }
    if (position == rover) {
        gfx_fill(x + 2, y + 2, 4, 4, UI_HINT);
        if (facing == NORTH || facing == SOUTH)
            gfx_fill(x + 3, y + (facing == NORTH ? 0 : 5), 2, 3, UI_TEXT);
        else
            gfx_fill(x + (facing == WEST ? 0 : 5), y + 3, 3, 2, UI_TEXT);
    } else if (drone_at(position) >= 0) {
        gfx_fill(x + 1, y + 2, 6, 4, DRONE_INK);
        gfx_fill(x + 3, y + 3, 2, 2, FIELD);
    }
    if (position == shot) gfx_fill(x + 3, y + 3, 2, 2, UI_TEXT);
}

static void draw_dirty(void)
{
    for (unsigned i = 0; i < CELLS; ++i)
        if (dirty[i]) {
            draw_cell(i);
            dirty[i] = 0;
        }
}

static void draw_score(unsigned stage)
{
    char text[] = "R1  RELAYS 3  HULL 3";
    text[1] = (char)('1' + stage);
    text[11] = (char)('0' + relays);
    text[19] = (char)('0' + hull);
    gfx_text(LEFT, 3, text, sizeof text - 1, 1, UI_ACCENT, UI_BG);
}

static unsigned exit_cell(void)
{
    return 2 * COLS - 2;
}

static void start(unsigned stage)
{
    gfx_fill(0, 0, H9_WIDTH, H9_HEIGHT, UI_BG);
    gfx_fill(LEFT, TOP, COLS * SIDE, ROWS * SIDE, FIELD);
    for (unsigned i = 0; i < CELLS; ++i) terrain[i] = dirty[i] = 0;
    /* Staggered pairs leave a connected outer loop and cross aisles. */
    for (unsigned y = 3; y < ROWS - 2; y += 3) {
        unsigned first = 3 + (y / 3 + stage) % 3;
        for (unsigned x = first; x < COLS - 3; x += 5) {
            terrain[y * COLS + x] = WALL;
            terrain[y * COLS + x + 1] = WALL;
        }
    }
    terrain[2 * COLS + 4 + stage] = RELAY;
    terrain[8 * COLS + 9 - stage] = RELAY;
    terrain[7 * COLS + 14 + stage] = RELAY;
    terrain[exit_cell()] = EXIT;
    relays = hull = 3;
    shot = NO_CELL;
    facing = EAST;
    move(&rover, (ROWS - 2) * COLS + 1);
    move(&drones[0], COLS + 2);
    move(&drones[1], 4 * COLS + 9);
    move(&drones[2], (ROWS - 2) * COLS + COLS - 2);
    for (unsigned i = 0; i < CELLS; ++i)
        if (terrain[i]) dirty[i] = 1;
    draw_dirty();
    draw_score(stage);
    ui_footer("2468 MOVE 5 FIRE BACK EXIT");
}

static int shoot(unsigned next)
{
    if (!passable(next)) return 1;
    int enemy = drone_at(next);
    if (enemy < 0) return 0;
    move(&drones[enemy], NO_CELL);
    return 1;
}

static void chase(void)
{
    for (unsigned i = 0; i < DRONES; ++i) {
        unsigned pos = drones[i];
        if (pos >= CELLS) continue;
        unsigned vertical = rover / COLS < pos / COLS ? NORTH : SOUTH;
        unsigned horizontal = rover % COLS < pos % COLS ? WEST : EAST;
        unsigned axis = next_random() & 1;
        if (pos % COLS == rover % COLS) axis = 0;
        if (pos / COLS == rover / COLS) axis = 1;
        unsigned direction = axis ? horizontal : vertical;
        unsigned next = step(pos, direction);
        if (!passable(next) || drone_at(next) >= 0)
            next = step(pos, next_random() & 3);
        if (!passable(next) || drone_at(next) >= 0) continue;
        if (next == rover) {
            --hull;
            move(&drones[i], NO_CELL);
            if (!hull) return;
        } else if (next == shot) {
            move(&drones[i], NO_CELL);
            move(&shot, NO_CELL);
        } else {
            move(&drones[i], next);
        }
    }
}

static void rover_action(unsigned key)
{
    switch (key) {
    case H9_KEY_2: facing = NORTH; break;
    case H9_KEY_4: facing = WEST; break;
    case KEY_6: facing = EAST; break;
    case KEY_8: facing = SOUTH; break;
    case H9_KEY_5:
    case H9_KEY_MENU:
        if (shot == NO_CELL) {
            unsigned next = step(rover, facing);
            shot_direction = facing;
            if (!shoot(next)) move(&shot, next);
        }
        return;
    default: return;
    }
    dirty[rover] = 1;
    unsigned next = step(rover, facing);
    if (!passable(next) || drone_at(next) >= 0) return;
    move(&rover, next);
    if (terrain[next] == RELAY) {
        terrain[next] = OPEN;
        --relays;
        if (hull < 3) ++hull;
        if (!relays) dirty[exit_cell()] = 1;
    }
}

static unsigned play(unsigned stage)
{
    start(stage);
    uint32_t now = RELAY_TICK;
    uint32_t moved = now, fired = now, chased = now;
    unsigned sample = h9_key(), held = sample;
    for (;;) {
        now = RELAY_TICK;
        unsigned key = h9_key();
        unsigned old_hull = hull, old_relays = relays;
        if (key != sample) sample = key;
        else if (key != held || (key && now - moved >= 12)) {
            if (key == H9_KEY_BACK) return 0;
            held = key;
            moved = now;
            rover_action(key);
        }
        if (now - fired >= 7) {
            fired = now;
            if (shot < CELLS) {
                unsigned next = step(shot, shot_direction);
                move(&shot, shoot(next) ? NO_CELL : next);
            }
        }
        if (now - chased >= 55 - stage * 11) {
            chased = now;
            chase();
        }
        draw_dirty();
        if (old_hull != hull || old_relays != relays) draw_score(stage);
        if (!hull) {
            gfx_text(47, 58, "ROVER LOST", 10, 1, UI_DANGER, UI_BG);
            gfx_wait_key();
            return 0;
        }
        if (!relays && rover == exit_cell()) return 1;
        h9_delay(10);
    }
}

unsigned module_main(const struct h9_api *api, unsigned self)
{
    (void)api;
    (void)self;
    rng = RELAY_TICK | 1;
    gfx_fill(0, 0, H9_WIDTH, H9_HEIGHT, UI_BG);
    gfx_text(14, 31, "BATTLE CITY", 11, 2, UI_ACCENT, UI_BG);
    gfx_text(20, 64, "LIGHT ALL 3 RELAYS", 18, 1, UI_TEXT, UI_BG);
    gfx_text(20, 78, "THEN REACH THE GATE", 19, 1, UI_TEXT, UI_BG);
    ui_footer("MENU START   BACK EXIT");
    if (gfx_wait_key() == H9_KEY_BACK) return 0;
    for (unsigned stage = 0; stage < STAGES; ++stage) {
        if (!play(stage)) return 0;
        gfx_wait_release();
    }
    gfx_text(35, 58, "SIGNAL RESTORED", 15, 1, UI_OK, UI_BG);
    gfx_wait_key();
    return 0;
}
