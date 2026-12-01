/* Original mine traversal game, inspired by the ladder-platform genre and
 * dkxce's TD-H9 Apps platform project. See ../LICENSE.dkxce.md. */
#include "app_theme.h"

#ifndef SHAFT_TICK
#define SHAFT_TICK (*(const volatile uint32_t *)0x1D8B0u)
#endif

enum { COLS = 20, ROWS = 12, SIDE = 8, TOP = 15, SHAFT = 10, STAGES = 3, VENTS = 3 };
enum { OPEN, ROCK, LADDER, KIT, HATCH };
enum { CAVERN = 0x18c8, STONE = 0x52a8, RAIL = 0xa4a9, BRASS = 0xed67 };
enum { KEY_6 = 8, KEY_8 = 10, AIR_START = 90 };
enum { TOP_DECK = 2, BOTTOM_DECK = 10 };

struct mine {
    uint8_t board[ROWS][COLS];
    uint8_t dirty[ROWS][COLS];
    uint8_t x, y, lift, target, kits, air, steam;
};

static struct mine mine;
static const uint8_t vent_y[VENTS] = { 5, 8, 10 };
static unsigned vent_x(unsigned stage, unsigned n)
{
    static const uint8_t columns[STAGES][VENTS] = { { 13, 6, 16 }, { 5, 13, 7 }, { 15, 15, 5 } };
    return columns[stage][n];
}

static void move(unsigned x, unsigned y)
{
    mine.dirty[mine.y][mine.x] = 1;
    mine.x = (uint8_t)x;
    mine.y = (uint8_t)y;
    mine.dirty[y][x] = 1;
}

static int vent_at(unsigned stage, unsigned x, unsigned y)
{
    for (unsigned i = 0; i < VENTS; ++i)
        if (vent_y[i] == y && vent_x(stage, i) == x) return 1;
    return 0;
}

static void draw_cell(unsigned stage, unsigned x, unsigned y)
{
    unsigned px = x * SIDE, py = TOP + y * SIDE;
    unsigned tile = mine.board[y][x];
    uint16_t ink = x == SHAFT ? 0x1064 : CAVERN;
    gfx_fill(px, py, SIDE, SIDE, tile == ROCK ? STONE : ink);
    if (tile == ROCK) {
        gfx_fill(px, py, SIDE, 2, RAIL);
    } else if (tile == LADDER) {
        gfx_fill(px + 2, py, 1, SIDE, BRASS);
        gfx_fill(px + 5, py, 1, SIDE, BRASS);
        gfx_fill(px + 2, py + 2, 4, 1, BRASS);
        gfx_fill(px + 2, py + 6, 4, 1, BRASS);
    } else if (tile == KIT) {
        gfx_fill(px + 2, py + 3, 4, 4, UI_ACCENT);
        gfx_fill(px + 3, py + 1, 2, 2, BRASS);
    } else if (tile == HATCH) {
        gfx_fill(px + 1, py + 1, 6, 7, mine.kits ? RAIL : UI_OK);
        gfx_fill(px + 3, py + 3, 2, 5, ink);
    }
    if (x == SHAFT && y == mine.lift) gfx_fill(px, py + 6, SIDE, 2, UI_HINT);
    if (vent_at(stage, x, y)) {
        gfx_fill(px + 1, py + 6, 6, 2, RAIL);
        if (mine.steam) gfx_fill(px + 2, py + 1, 4, 5, UI_DANGER);
    }
    if (x == mine.x && y == mine.y) {
        gfx_fill(px + 2, py + 3, 4, 3, UI_HINT);
        gfx_fill(px + 3, py + 1, 3, 2, UI_TEXT);
    }
}

static void draw_dirty(unsigned stage)
{
    for (unsigned y = 0; y < ROWS; ++y)
        for (unsigned x = 0; x < COLS; ++x)
            if (mine.dirty[y][x]) {
                draw_cell(stage, x, y);
                mine.dirty[y][x] = 0;
            }
}

static void draw_score(unsigned stage)
{
    char text[] = "M1  KITS 4  AIR 90";
    text[1] = (char)('1' + stage);
    text[9] = (char)('0' + mine.kits);
    text[16] = (char)('0' + mine.air / 10);
    text[17] = (char)('0' + mine.air % 10);
    gfx_text(3, 3, text, sizeof text - 1, 1, UI_ACCENT, UI_BG);
}

static void start(unsigned stage)
{
    mine.x = 1;
    mine.y = BOTTOM_DECK;
    mine.lift = mine.target = BOTTOM_DECK;
    mine.kits = 4;
    mine.air = AIR_START;
    mine.steam = 0;
    gfx_fill(0, 0, H9_WIDTH, H9_HEIGHT, UI_BG);
    gfx_fill(0, TOP, H9_WIDTH, ROWS * SIDE, CAVERN);
    gfx_fill(SHAFT * SIDE, TOP, SIDE, ROWS * SIDE, 0x1064);
    for (unsigned y = 0; y < ROWS; ++y) {
        unsigned floor = y == 3 || y == 6 || y == 9 || y == ROWS - 1;
        for (unsigned x = 0; x < COLS; ++x)
            mine.board[y][x] = (uint8_t)(floor && (x != SHAFT || y == ROWS - 1) ? ROCK : OPEN);
    }
    /* Separate ladders connect the lower decks. The top deck needs the lift. */
    for (unsigned y = 8; y <= BOTTOM_DECK; ++y) mine.board[y][4 + stage] = LADDER;
    for (unsigned y = 5; y <= 8; ++y) mine.board[y][15 - stage] = LADDER;
    mine.board[BOTTOM_DECK][3 + stage] = KIT;
    mine.board[8][17 - stage] = KIT;
    mine.board[5][2 + stage] = KIT;
    mine.board[TOP_DECK][3 + stage] = KIT;
    mine.board[TOP_DECK][COLS - 2] = HATCH;
    for (unsigned y = 0; y < ROWS; ++y)
        for (unsigned x = 0; x < COLS; ++x)
            mine.dirty[y][x] = mine.board[y][x] != OPEN;
    mine.dirty[mine.y][mine.x] = 1;
    mine.dirty[mine.lift][SHAFT] = 1;
    for (unsigned i = 0; i < VENTS; ++i) mine.dirty[vent_y[i]][vent_x(stage, i)] = 1;
    draw_dirty(stage);
    draw_score(stage);
    ui_footer("46 RUN 28 CLIMB 5 LIFT");
}

static int open(unsigned x, unsigned y)
{
    return x < COLS && y < ROWS && mine.board[y][x] != ROCK;
}

static int ladder(unsigned x, unsigned y)
{
    return y < ROWS && mine.board[y][x] == LADDER;
}

static int on_lift(void)
{
    return mine.x == SHAFT && mine.y == mine.lift;
}

static void action(unsigned key)
{
    unsigned x = mine.x, y = mine.y;
    if (key == H9_KEY_4) --x;
    else if (key == KEY_6) ++x;
    else if (key == H9_KEY_2 || key == KEY_8) {
        y = key == H9_KEY_2 ? y - 1 : y + 1;
        if (!ladder(x, mine.y) && !ladder(x, y)) return;
    } else if (key == H9_KEY_5 || key == H9_KEY_MENU) {
        if (on_lift()) {
            if (mine.lift == mine.target)
                mine.target = mine.lift == TOP_DECK ? BOTTOM_DECK : TOP_DECK;
        } else if ((x == SHAFT - 1 || x == SHAFT + 1) &&
                   (y == TOP_DECK || y == 5 || y == 8 || y == BOTTOM_DECK)) {
            mine.target = (uint8_t)y;
        }
        return;
    } else {
        return;
    }
    if (open(x, y)) move(x, y);
}

static void advance_lift(void)
{
    if (mine.lift == mine.target) return;
    unsigned riding = on_lift();
    mine.dirty[mine.lift][SHAFT] = 1;
    if (mine.lift < mine.target) ++mine.lift;
    else --mine.lift;
    if (riding) move(SHAFT, mine.lift);
    mine.dirty[mine.lift][SHAFT] = 1;
}

static void advance_air(unsigned amount)
{
    mine.air = (uint8_t)(mine.air > amount ? mine.air - amount : 0);
}

static unsigned play(unsigned stage)
{
    start(stage);
    uint32_t now = SHAFT_TICK;
    uint32_t moved = now, lifted = now, fell = now, vented = now, breath = now;
    unsigned sample = h9_key(), held = sample, burned = 0;
    for (;;) {
        now = SHAFT_TICK;
        unsigned key = h9_key(), air = mine.air, kits = mine.kits;
        if (key != sample) sample = key;
        else if (key != held || (key && key != H9_KEY_5 && key != H9_KEY_MENU && now - moved >= 12)) {
            if (key == H9_KEY_BACK) return 0;
            held = key;
            moved = now;
            action(key);
        }
        if (now - lifted >= 17) {
            lifted = now;
            advance_lift();
        }
        if (now - fell >= 12) {
            fell = now;
            if (!on_lift() && !ladder(mine.x, mine.y) && open(mine.x, mine.y + 1))
                move(mine.x, mine.y + 1);
        }
        if (now - vented >= (mine.steam ? 45 : 170 - stage * 30)) {
            vented = now;
            mine.steam ^= 1;
            burned = 0;
            for (unsigned i = 0; i < VENTS; ++i) mine.dirty[vent_y[i]][vent_x(stage, i)] = 1;
        }
        if (now - breath >= 100) {
            breath = now;
            advance_air(1);
        }
        if (!burned && mine.steam && vent_at(stage, mine.x, mine.y)) {
            advance_air(8);
            burned = 1;
        }
        uint8_t *tile = &mine.board[mine.y][mine.x];
        if (*tile == KIT) {
            *tile = OPEN;
            --mine.kits;
            mine.dirty[mine.y][mine.x] = 1;
            if (!mine.kits) mine.dirty[TOP_DECK][COLS - 2] = 1;
        }
        draw_dirty(stage);
        if (air != mine.air || kits != mine.kits) draw_score(stage);
        if (!mine.air) {
            gfx_text(49, 58, "AIR EMPTY", 9, 1, UI_DANGER, UI_BG);
            gfx_wait_key();
            return 0;
        }
        if (!mine.kits && *tile == HATCH) return 1;
        h9_delay(10);
    }
}

unsigned module_main(const struct h9_api *api, unsigned self)
{
    (void)api;
    (void)self;
    gfx_fill(0, 0, H9_WIDTH, H9_HEIGHT, UI_BG);
    gfx_text(8, 30, "SHAFT RUNNER", 12, 2, UI_ACCENT, UI_BG);
    gfx_text(15, 61, "PICK UP 4 SURVEY KITS", 21, 1, UI_TEXT, UI_BG);
    gfx_text(15, 75, "EXIT THROUGH THE HATCH", 22, 1, UI_TEXT, UI_BG);
    ui_footer("MENU START   BACK EXIT");
    if (gfx_wait_key() == H9_KEY_BACK) return 0;
    for (unsigned stage = 0; stage < STAGES; ++stage) {
        if (!play(stage)) return 0;
        gfx_wait_release();
    }
    gfx_text(32, 58, "SURVEY COMPLETE", 15, 1, UI_OK, UI_BG);
    gfx_wait_key();
    return 0;
}
