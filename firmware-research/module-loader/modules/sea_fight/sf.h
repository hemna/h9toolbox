#ifndef SF_H
#define SF_H

#include <stdint.h>
#include "gfx.h"
#include "h9mod.h"

#ifndef TICK
#define TICK (*(const volatile uint32_t *)0x1D8B0)
#endif

enum { KEY_0 = 2, KEY_1 = 3, KEY_2 = 4, KEY_4 = 6, KEY_5 = 7, KEY_6 = 8,
       KEY_8 = 10, KEY_9 = 11, KEY_MENU = 12, KEY_BACK = 15,
       KEY_STAR = 0x13, KEY_HASH = 0x14 };
enum { N = 10, CELL = 7, MY_X = 6, EN_X = 84, GRID_Y = 24 };
enum { C_WATER, C_SHIP, C_MISS, C_HIT };
enum { COL_SEA = 0x0015, COL_SHIP = 0x07E0, COL_MISS = 0xC618, COL_HIT = 0xF800, COL_CUR = 0xFFE0 };
enum { FIRE_TIMEOUT = 1500u };

#define AT(g, x, y) ((g)[(y) * N + (x)])

struct sf {
    uint8_t my[100], en[100];
#ifndef H9_ARCADE_RADIO
    uint8_t real[100], vis[100];
    int8_t qx[32], qy[32];
#endif
    char room[2];
    int8_t cx, cy, fx, fy, lx, ly, ox, oy;
    uint8_t myhp, enhp, klast, kseen;
    uint8_t aprs, turn, started, pending, timeout;
    uint32_t rng, ftick;
};

extern struct sf sf_state;
#define SF (&sf_state)

unsigned sf_key(void);
uint32_t sf_rnd(void);
void sf_status(const char *m, uint16_t c);
void sf_cell(int bx, int x, int y, uint8_t st, int cur);
void sf_redraw(void);
void sf_board(void);
void sf_place(uint8_t *g);
int sf_sunk(uint8_t *orig, uint8_t *dmg, int x, int y);
void sf_sink(uint8_t *g, int bx, int x, int y);
void sf_count_hp(void);
void sf_init(void);
void sf_play(void (*do_fire)(void), void (*on_tick)(void));

extern const int8_t SF_DX[4], SF_DY[4];
void sf_cpu_fire(void);

#endif
