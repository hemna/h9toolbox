#ifndef PL_H
#define PL_H

#include <stdint.h>
#include "gfx.h"
#include "h9mod.h"

#ifndef TICK
#define TICK (*(const volatile uint32_t *)0x1D8B0)
#endif

enum { KEY_0 = 2, KEY_1 = 3, KEY_2 = 4, KEY_3 = 5, KEY_4 = 6, KEY_5 = 7,
       KEY_6 = 8, KEY_8 = 10, KEY_9 = 11, KEY_MENU = 12, KEY_BACK = 15,
       KEY_STAR = 0x13, KEY_HASH = 0x14 };
enum { FP_SHIFT = 8, TBL_X = 8, TBL_Y = 18, TBL_W = 144, TBL_H = 104,
       BALL_R = 3, POCK_R = 6, MAX_BALLS = 10 };
enum { COL_CLOTH = 0x03E0, COL_BORDER = 0x8200, COL_AIM = 0xFFE0 };
enum { ST_AIM = 0, ST_ROLL = 1, ST_WIN = 2, ST_LOSE = 3 };

#define TO_FP(v) ((int32_t)(v) * (1 << FP_SHIFT))
#define TO_PX(v) ((int)((v) >> FP_SHIFT))

struct pl_ball {
    int32_t x, y;
    int16_t vx, vy;
    uint8_t ox, oy, active;
};

struct pl {
    struct pl_ball balls[MAX_BALLS];
    char room[2];
    int16_t aim;
    uint8_t power, state, klast, kseen;
    uint8_t aprs, turn;
    uint32_t last_tick;
};

extern struct pl pl_state;
#define PL (&pl_state)

unsigned pl_key(void);
void pl_reset(void);
void pl_hud(void);
void pl_render(void);
void pl_strike(int angle, int power);
int pl_step(void);
void pl_after_rest(void);
int pl_ended(void);
void pl_show_end(void);
void pl_pack_sync(uint8_t *dst);
int pl_apply_sync(const uint8_t *src, unsigned result);
void pl_play(void (*do_shot)(void), void (*on_tick)(void), void (*on_rest)(void), void (*on_retry)(void));

#endif
