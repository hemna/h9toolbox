/* Adapted from dkxce's TD-H9 Apps (myapps/8ballpool/src/8ballpool.c).
 * SPDX-License-Identifier: MIT. See ../LICENSE.dkxce.md. */
#include <stdint.h>
#include "app_theme.h"

#define TICK (*(const volatile uint32_t *)0x1D8B0)

/* TD-H9 key codes */
enum {
    KEY_1    = 3,
    KEY_2    = 4,
    KEY_3    = 5,
    KEY_4    = 6,
    KEY_5    = 7,
    KEY_6    = 8,
    KEY_8    = 10,
    KEY_BACK = 15,
    KEY_STAR = 0x13
};

/* Table dimensions in pixels and Q8 fixed point (256 units per pixel) */
#define FP_SHIFT  8
#define TO_FP(v)  ((int32_t)(v) * (1 << FP_SHIFT))
#define TO_PX(v)  ((int)((v) >> FP_SHIFT))

#define TBL_X     8
#define TBL_Y     20
#define TBL_W     144
#define TBL_H     102
#define BALL_R    3
#define POCK_R    6
#define MAX_BALLS 10 /* 0: white cue ball, 1–8: colored balls, 9: black eight ball */

/* RGB565 colors */
#define COL_CLOTH  0x03E0 /* Green cloth */
#define COL_BORDER 0x8200 /* Wood rail */
#define COL_AIM    0xFFE0 /* Yellow aiming guide */

static const uint16_t BALL_COLORS[MAX_BALLS] = {
    0xFFFF, /* 0: white cue ball */
    0xFFE0, /* 1: yellow */
    0x001F, /* 2: blue */
    0xF800, /* 3: red */
    0xF81F, /* 4: magenta */
    0xFD20, /* 5: orange */
    0x07E0, /* 6: lime */
    0x07FF, /* 7: cyan */
    0xC618, /* 8: silver */
    0x2104  /* 9: black eight ball */
};

static const int16_t POCKET_X[] = {
    TBL_X, TBL_X + TBL_W / 2, TBL_X + TBL_W,
    TBL_X, TBL_X + TBL_W / 2, TBL_X + TBL_W
};
static const int16_t POCKET_Y[] = {
    TBL_Y, TBL_Y, TBL_Y,
    TBL_Y + TBL_H, TBL_Y + TBL_H, TBL_Y + TBL_H
};
#define POCKET_COUNT (sizeof POCKET_X / sizeof POCKET_X[0])

/* Q10 integer sine table at 10-degree intervals */
static int32_t sin_deg(int a)
{
    static const uint16_t T[10] = { 0, 178, 350, 512, 658, 784, 887, 962, 1008, 1024 };
    a %= 360;
    if (a < 0) a += 360;
    int neg = (a >= 180);
    a %= 180;
    if (a > 90) a = 180 - a;
    int i = a / 10, f = a % 10;
    int32_t v = (int32_t)T[i] + (i < 9 ? ((int32_t)T[i + 1] - (int32_t)T[i]) * f / 10 : 0);
    return neg ? -v : v;
}
static int32_t cos_deg(int a) { return sin_deg(a + 90); }

/* Integer square root */
static uint32_t isqrt(uint32_t n)
{
    if (!n) return 0;
    uint32_t x = n, y = x / 2u + 1u;
    while (y < x) { x = y; y = (x + n / x) / 2u; }
    return x;
}

struct ball {
    int32_t x, y;   /* Q8 position */
    int32_t vx, vy; /* Q8 velocity */
    int16_t ox, oy; /* Last drawn pixel center. ox == 0 means undrawn. */
    uint8_t active;
};

static struct ball balls[MAX_BALLS];
static int aim_angle;
static int shot_power; /* 2..11 */
static uint32_t shots_taken;
static uint8_t game_state; /* 0: aiming, 1: balls moving, 2: won, 3: lost */

static void num_to_str(char *d, uint32_t v)
{
    char t[10];
    unsigned n = 0;
    do { t[n++] = (char)('0' + v % 10u); v /= 10u; } while (v && n < 10);
    while (n) *d++ = t[--n];
    *d = 0;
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

static void draw_pockets(void)
{
    for (unsigned i = 0; i < POCKET_COUNT; i++) {
        gfx_fill(POCKET_X[i] - 4, POCKET_Y[i] - 4, 9, 9, GFX_BLACK);
    }
}

static void draw_table(void)
{
    gfx_fill(TBL_X - 4, TBL_Y - 4, TBL_W + 9, TBL_H + 9, COL_BORDER);
    gfx_fill(TBL_X, TBL_Y, TBL_W + 1, TBL_H + 1, COL_CLOTH);
    draw_pockets();
}

/* Draw a complete ball and remember its position */
static void draw_ball(int idx)
{
    struct ball *b = &balls[idx];
    if (!b->active) { b->ox = 0; return; }
    int ix = TO_PX(b->x + 128);
    int iy = TO_PX(b->y + 128);
    uint16_t c = BALL_COLORS[idx];

    gfx_fill(ix - 2, iy - 3, 5, 7, c);
    gfx_fill(ix - 3, iy - 2, 7, 5, c);
    gfx_fill(ix - 1, iy - 1, 2, 2, GFX_WHITE);
    b->ox = (int16_t)ix;
    b->oy = (int16_t)iy;
}

static void draw_aim_line(void)
{
    if (!balls[0].active) return;
    int32_t cs = cos_deg(aim_angle);
    int32_t sn = sin_deg(aim_angle);
    int bx = TO_PX(balls[0].x + 128);
    int by = TO_PX(balls[0].y + 128);

    for (int dist = 8; dist <= 44; dist += 6) {
        int ax = bx + (int)((dist * cs) >> 10);
        int ay = by + (int)((dist * sn) >> 10);
        if (ax <= TBL_X + 2 || ax >= TBL_X + TBL_W - 2 ||
            ay <= TBL_Y + 2 || ay >= TBL_Y + TBL_H - 2) break;
        gfx_fill(ax, ay, 2, 2, COL_AIM);
    }
}

static void draw_hud(void)
{
    char buf[12];
    gfx_fill(0, 0, H9_WIDTH, 16, GFX_BLACK);

    gfx_text(2, 0, "8 BALL POOL", 11, 1, UI_ACCENT, UI_BG);
    gfx_text(71, 0, "S:", 2, 1, UI_TEXT, UI_BG);
    num_to_str(buf, shots_taken);
    gfx_text(83, 0, buf, 5, 1, UI_TEXT, UI_BG);
    gfx_text(116, 0, "*:PAUSE", 7, 1, UI_HINT, UI_BG);

    gfx_text(2, 8, "46:AIM", 6, 1, UI_HINT, UI_BG);
    gfx_text(39, 8, "28:PWR", 6, 1, UI_HINT, UI_BG);
    gfx_fill(76, 9, 34, 6, 0x4208);
    gfx_fill(76, 9, shot_power * 3, 6, (shot_power > 8) ? GFX_RED : 0x07E0);
    gfx_text(111, 8, "5:HIT", 5, 1, UI_HINT, UI_BG);
    gfx_text(142, 8, "B:X", 3, 1, UI_HINT, UI_BG);
}

static void reset_rack(void)
{
    balls[0].x = TO_FP(TBL_X + 36);
    balls[0].y = TO_FP(TBL_Y + TBL_H / 2);
    balls[0].vx = balls[0].vy = 0;
    balls[0].active = 1;

    int32_t start_x = TO_FP(TBL_X + 96);
    int32_t mid_y   = TO_FP(TBL_Y + TBL_H / 2);
    int32_t step_y  = 1850; /* Approximately 7.22 pixels in Q8 */
    int32_t step_x  = 1640; /* Approximately 6.40 pixels in Q8 */

    static const int order[9] = { 1, 2, 3, 4, 9, 5, 6, 7, 8 };
    int k = 0;

    for (int col = 0; col < 4; col++) {
        int count = (col < 3) ? (col + 1) : 3;
        int32_t cx = start_x + col * step_x;
        int32_t sy = mid_y - ((count - 1) * step_y) / 2;
        for (int row = 0; row < count && k < 9; row++) {
            int b = order[k++];
            balls[b].x = cx;
            balls[b].y = sy + row * step_y;
            balls[b].vx = balls[b].vy = 0;
            balls[b].active = 1;
        }
    }

    aim_angle = 0;
    shot_power = 7;
    shots_taken = 0;
    game_state = 0;
}

static int step_physics(void)
{
    int moving = 0;
    int32_t pock_r = TO_FP(POCK_R);
    int32_t pock_r2 = pock_r * pock_r;

    int32_t min_x = TO_FP(TBL_X + BALL_R);
    int32_t max_x = TO_FP(TBL_X + TBL_W - BALL_R);
    int32_t min_y = TO_FP(TBL_Y + BALL_R);
    int32_t max_y = TO_FP(TBL_Y + TBL_H - BALL_R);

    for (int i = 0; i < MAX_BALLS; i++) {
        if (!balls[i].active) continue;

        balls[i].x += balls[i].vx;
        balls[i].y += balls[i].vy;

        /* Cloth friction and a cutoff for speeds too small to see. */
        balls[i].vx = (balls[i].vx * 241) >> 8;
        balls[i].vy = (balls[i].vy * 241) >> 8;
        if (balls[i].vx > -18 && balls[i].vx < 18) balls[i].vx = 0;
        if (balls[i].vy > -18 && balls[i].vy < 18) balls[i].vy = 0;

        if (balls[i].vx != 0 || balls[i].vy != 0) moving = 1;

        /* Check if the ball entered a pocket */
        int pocketed = 0;
        for (unsigned p = 0; p < POCKET_COUNT; p++) {
            int32_t dx = balls[i].x - TO_FP(POCKET_X[p]);
            int32_t dy = balls[i].y - TO_FP(POCKET_Y[p]);
            /* Reject distant balls before squaring the Q8 offsets. */
            if (dx < -pock_r || dx > pock_r || dy < -pock_r || dy > pock_r) continue;
            if ((dx * dx + dy * dy) <= pock_r2) {
                pocketed = 1;
                break;
            }
        }

        if (pocketed) {
            balls[i].active = 0;
            balls[i].vx = balls[i].vy = 0;

            if (i == 9) {
                int rem = 0;
                for (int c = 1; c <= 8; c++) if (balls[c].active) rem++;
                game_state = (rem == 0) ? 2 : 3;
            }
            continue;
        }

        /* Bounce off the rails, retaining 218/256 of the velocity */
        if (balls[i].x < min_x) {
            balls[i].x = min_x;
            balls[i].vx = (-balls[i].vx * 218) >> 8;
        } else if (balls[i].x > max_x) {
            balls[i].x = max_x;
            balls[i].vx = (-balls[i].vx * 218) >> 8;
        }

        if (balls[i].y < min_y) {
            balls[i].y = min_y;
            balls[i].vy = (-balls[i].vy * 218) >> 8;
        } else if (balls[i].y > max_y) {
            balls[i].y = max_y;
            balls[i].vy = (-balls[i].vy * 218) >> 8;
        }
    }

    /* Integer elastic collisions between balls */
    int32_t min_dist  = TO_FP(BALL_R * 2);
    int32_t min_dist2 = min_dist * min_dist;

    for (int i = 0; i < MAX_BALLS; i++) {
        if (!balls[i].active) continue;
        for (int j = i + 1; j < MAX_BALLS; j++) {
            if (!balls[j].active) continue;

            int32_t dx = balls[j].x - balls[i].x;
            int32_t dy = balls[j].y - balls[i].y;
            if (dx <= -min_dist || dx >= min_dist || dy <= -min_dist || dy >= min_dist) continue;
            int32_t d2 = dx * dx + dy * dy;

            if (d2 > 0 && d2 < min_dist2) {
                int32_t dist = (int32_t)isqrt((uint32_t)d2);
                /* Collision normal in Q8 */
                int32_t nx = TO_FP(dx) / dist;
                int32_t ny = TO_FP(dy) / dist;

                /* Separate overlapping balls */
                int32_t overlap = (min_dist - dist) / 2;
                balls[i].x -= (nx * overlap) >> 8;
                balls[i].y -= (ny * overlap) >> 8;
                balls[j].x += (nx * overlap) >> 8;
                balls[j].y += (ny * overlap) >> 8;

                /* Exchange momentum */
                int32_t rvx = balls[j].vx - balls[i].vx;
                int32_t rvy = balls[j].vy - balls[i].vy;
                int32_t vel_norm = (rvx * nx + rvy * ny) >> 8;

                if (vel_norm < 0) {
                    int32_t imp = (vel_norm * 235) >> 8;
                    balls[i].vx += (imp * nx) >> 8;
                    balls[i].vy += (imp * ny) >> 8;
                    balls[j].vx -= (imp * nx) >> 8;
                    balls[j].vy -= (imp * ny) >> 8;
                    moving = 1;
                }
            }
        }
    }

    /* Collision separation can nudge a ball across the cushion. */
    for (int i = 0; i < MAX_BALLS; i++) {
        if (!balls[i].active) continue;
        if (balls[i].x < min_x) balls[i].x = min_x;
        if (balls[i].x > max_x) balls[i].x = max_x;
        if (balls[i].y < min_y) balls[i].y = min_y;
        if (balls[i].y > max_y) balls[i].y = max_y;
    }

    return moving;
}

static void render_scene(void)
{
    draw_table();
    for (int i = 0; i < MAX_BALLS; i++) draw_ball(i);
    if (game_state == 0) draw_aim_line();
}

/* Erase previous positions first, then redraw pockets and balls so the
 * erasures cannot cut into a nearby ball or leave cloth over a pocket. */
static void update_sim(void)
{
    int changed = 0;
    for (int i = 0; i < MAX_BALLS; i++) {
        struct ball *b = &balls[i];
        if (!b->ox || (b->active && TO_PX(b->x + 128) == b->ox && TO_PX(b->y + 128) == b->oy)) continue;
        gfx_fill(b->ox - BALL_R, b->oy - BALL_R, 2 * BALL_R + 1, 2 * BALL_R + 1, COL_CLOTH);
        changed = 1;
    }
    if (!changed) return;
    draw_pockets();
    for (int i = 0; i < MAX_BALLS; i++) draw_ball(i);
}

unsigned module_main(const struct h9_api *api, unsigned self)
{
    (void)api;
    (void)self;

    gfx_fill(0, 0, H9_WIDTH, H9_HEIGHT, GFX_BLACK);
    reset_rack();
    draw_hud();
    render_scene();

    uint32_t last_tick = TICK;
    key_last = key_seen = h9_key();

    for (;;) {
        uint32_t now = TICK;
        unsigned k = poll_key();

        /* Back exits to Toolbox */
        if (k == KEY_BACK) return 0;

        /* * pauses the game */
        if (k == KEY_STAR) {
            gfx_text(116, 0, "PAUSED ", 7, 1, COL_AIM, GFX_BLACK);
            gfx_wait_release();
            for (;;) {
                unsigned pk = poll_key();
                if (pk == KEY_STAR) break;
                if (pk == KEY_BACK) return 0;
                h9_delay(10);
            }
            gfx_wait_release();
            draw_hud();
            last_tick = TICK;
            continue;
        }

        if (game_state == 0 && k != 0) {
            int need_draw = 0;
            if (k == KEY_4)      { aim_angle = (aim_angle + 355) % 360; need_draw = 1; }
            else if (k == KEY_6) { aim_angle = (aim_angle + 5) % 360;   need_draw = 1; }
            else if (k == KEY_1) { aim_angle = (aim_angle + 359) % 360; need_draw = 1; }
            else if (k == KEY_3) { aim_angle = (aim_angle + 1) % 360;   need_draw = 1; }
            else if (k == KEY_2 && shot_power < 11) { shot_power++; draw_hud(); }
            else if (k == KEY_8 && shot_power > 2)  { shot_power--; draw_hud(); }
            else if (k == KEY_5) {
                /* Q8 shot speed, about 170 units per power level */
                int32_t spd = (int32_t)shot_power * 170;
                balls[0].vx = (spd * cos_deg(aim_angle)) >> 10;
                balls[0].vy = (spd * sin_deg(aim_angle)) >> 10;
                shots_taken++;
                game_state = 1;
                draw_hud();
                need_draw = 1;
            }

            if (need_draw) render_scene();
            if (game_state == 1) last_tick = TICK;
            h9_delay(game_state == 1 ? 10 : 40);
            continue;
        }

        if (game_state == 1 && (now - last_tick) >= 2u) {
            last_tick = now;
            int still_moving = step_physics();
            update_sim();

            if (!still_moving && game_state == 1) {
                if (!balls[0].active) {
                    balls[0].x = TO_FP(TBL_X + 36);
                    balls[0].y = TO_FP(TBL_Y + TBL_H / 2);
                    balls[0].vx = balls[0].vy = 0;
                    balls[0].active = 1;
                    shots_taken++;
                    draw_hud();
                }
                game_state = 0;
                render_scene();
            }

            if (game_state == 2 || game_state == 3) {
                gfx_fill(34, 58, 92, 16, GFX_BLACK);
                if (game_state == 2) {
                    gfx_text(44, 62, "YOU WIN!", 10, 1, 0x07E0, GFX_BLACK);
                } else {
                    gfx_text(38, 62, "8-BALL FOUL", 12, 1, GFX_RED, GFX_BLACK);
                }
                gfx_wait_release();
                unsigned next = gfx_wait_key();
                if (next == KEY_BACK) return 0;
                key_last = key_seen = next;
                reset_rack();
                draw_hud();
                render_scene();
            }
        }

        h9_delay(10);
    }
}
