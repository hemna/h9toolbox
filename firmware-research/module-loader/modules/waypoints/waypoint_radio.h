#ifndef H9_WAYPOINT_RADIO_H
#define H9_WAYPOINT_RADIO_H

#include "waypoint_ui.h"

#define NOR_READY (*(const volatile uint16_t *)0x12234u == 0x5AA5u)

static int read_nor(void *ctx, uint32_t address, void *dst, unsigned size)
{
    if (!NOR_READY) return 0;
    ((const struct h9_api *)ctx)->read(dst, address, size);
    return 1;
}

static int program_nor(void *ctx, uint32_t address, const void *src, unsigned size)
{
    (void)ctx;
    if (!NOR_READY || address < WP_SECTOR_A || address >= WP_SECTOR_B + 4096u ||
        size != 16 || address % 16) return 0;
    ((void (*)(const void *, uint32_t, unsigned))0x01E5006Eu)(src, address, size);
    return 1;
}

static int erase_nor(void *ctx, uint32_t address)
{
    (void)ctx;
    if (!NOR_READY || (address != WP_SECTOR_A && address != WP_SECTOR_B)) return 0;
    ((void (*)(uint32_t))0x01E50000u)(address >> 12);
    return 1;
}

static inline struct tsp_io waypoint_io(const struct h9_api *api)
{
    uint32_t firmware = api->version >= 5 ? api->firmware : 0;
    unsigned version = firmware & 0xFFFFFFu, rc = firmware >> 24;
    return (struct tsp_io){ .ctx = (void *)api, .read = read_nor, .program = program_nor, .erase = erase_nor,
                            .sector = { WP_SECTOR_A, WP_SECTOR_B },
                            .ownership_approved = version > 0x00010Au || (version == 0x00010Au && (!rc || rc >= 3)) };
}

static inline void message(const char *title, const char *body)
{
    screen(title, "PRESS ANY KEY");
    gfx_text(UI_LEFT, 55, body, UI_CELLS, 1, UI_TEXT, UI_BG);
    next_key();
}

static inline void outcome(enum waypoint_status result)
{
    if (result == WP_OK) return;
    message(TRACKSVR_TITLE, result == WP_FULL ? "WAYPOINT LIST IS FULL" :
            (result == WP_LOCKED || result == WP_REPAIRABLE) ? "STORAGE IS READ ONLY" : "SAVE FAILED");
}

#endif
