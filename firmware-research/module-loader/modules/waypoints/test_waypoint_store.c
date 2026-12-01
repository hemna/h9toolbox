#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "waypoint_store.h"

enum { SECTOR = 4096, GAME_DIRECTORY = 0xA1F000 };
static uint8_t bank[2 * SECTOR], directory[SECTOR];
static unsigned programs, erases, fail_at, torn_bytes;

static int read_nor(void *ctx, uint32_t at, void *p, unsigned n)
{
    (void)ctx;
    if (at >= GAME_DIRECTORY && at + n <= GAME_DIRECTORY + SECTOR) {
        memcpy(p, directory + at - GAME_DIRECTORY, n);
    } else {
        assert(at >= WP_SECTOR_A && at + n <= WP_SECTOR_A + sizeof bank);
        memcpy(p, bank + at - WP_SECTOR_A, n);
    }
    return 1;
}

static int program_nor(void *ctx, uint32_t at, const void *p, unsigned n)
{
    (void)ctx;
    assert(n == 16 && at % n == 0 && at >= WP_SECTOR_A && at + n <= WP_SECTOR_A + sizeof bank);
    int cut = ++programs == fail_at;
    for (unsigned i = 0; i < (cut ? torn_bytes : n); ++i) bank[at - WP_SECTOR_A + i] &= ((const uint8_t *)p)[i];
    return !cut;
}

static int erase_nor(void *ctx, uint32_t at)
{
    (void)ctx;
    assert(at == WP_SECTOR_A || at == WP_SECTOR_B);
    memset(bank + at - WP_SECTOR_A, 0xFF, SECTOR);
    ++erases;
    return 1;
}

static const struct tsp_io io = {
    .read = read_nor, .program = program_nor, .erase = erase_nor,
    .sector = { WP_SECTOR_A, WP_SECTOR_B }, .ownership_approved = 1,
};

static void reset(void)
{
    memset(bank, 0xFF, sizeof bank);
    memset(directory, 0xFF, sizeof directory);
    programs = erases = fail_at = torn_bytes = 0;
}

static void put32(unsigned at, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i) directory[at + i] = (uint8_t)(value >> (8 * i));
}

static void game_claim(uint32_t at, uint32_t size)
{
    memcpy(directory, "H9DATA01", 8);
    put32(8, 1);
    put32(12, size);
    put32(80, 1);
    put32(84, at);
    put32(88, size);
    uint16_t crc = 0;
    for (unsigned i = 0; i < 92; ++i) {
        crc ^= (uint16_t)directory[i] << 8;
        for (unsigned j = 0; j < 8; ++j)
            crc = (uint16_t)((crc << 1) ^ (crc & 0x8000u ? 0x1021u : 0));
    }
    directory[92] = (uint8_t)crc;
    directory[93] = (uint8_t)(crc >> 8);
}

static void check(const struct waypoint_db *db, unsigned i, const struct waypoint *expected)
{
    struct waypoint saved;
    assert(waypoint_get(db, i, &saved));
    assert(memcmp(&saved, expected, sizeof saved) == 0);
}

int main(void)
{
    const struct waypoint home = { "HOME    ", 50721588, -198765 };
    const struct waypoint hut = { "TRAILHUT", -90000000, 180000000 };
    struct waypoint_db db, stale;

    reset();
    assert(waypoint_open(&db, &io) == WP_OK && !db.count);
    assert(waypoint_write(&db, WP_APPEND, 0, &home) == WP_OK && db.count == 1);
    stale = db;
    assert(waypoint_write(&db, WP_APPEND, 0, &hut) == WP_OK && db.count == 2);
    assert(waypoint_write(&stale, WP_CLEAR, 0, NULL) == WP_LOCKED);
    assert(waypoint_open(&db, &io) == WP_OK && db.count == 2);
    check(&db, 0, &home);
    check(&db, 1, &hut);

    /* Power loss during either body or commit preserves the prior snapshot. */
    for (unsigned cut = 1; cut <= 4; ++cut) {
        fail_at = programs + cut;
        torn_bytes = cut == 1 ? 8 : 3;
        assert(waypoint_write(&db, WP_REPLACE, 0, &hut) == WP_IO);
        assert(waypoint_open(&db, &io) == WP_OK && db.count == 2);
        check(&db, 0, &home);
        check(&db, 1, &hut);
    }
    fail_at = 0;
    assert(waypoint_write(&db, WP_REPLACE, 0, &hut) == WP_OK);
    check(&db, 0, &hut);
    assert(waypoint_write(&db, WP_DELETE, 0, NULL) == WP_OK && db.count == 1);
    check(&db, 0, &hut);
    assert(waypoint_write(&db, WP_CLEAR, 0, NULL) == WP_OK);
    assert(waypoint_open(&db, &io) == WP_OK && db.count == 0);

    /* The old upload directory can claim a sector even before it is written. */
    reset();
    game_claim(WP_SECTOR_A - SECTOR, SECTOR + 1);
    assert(waypoint_open(&db, &io) == WP_LOCKED);
    assert(waypoint_write(&db, WP_APPEND, 0, &home) == WP_LOCKED && !erases && !programs);
    reset();
    game_claim(WP_SECTOR_A - SECTOR, SECTOR);
    assert(waypoint_open(&db, &io) == WP_OK);
    assert(waypoint_write(&db, WP_APPEND, 0, &home) == WP_OK);
    bank[SECTOR + 27] = 0;
    assert(waypoint_open(&db, &io) == WP_LOCKED && db.count == 1);
    check(&db, 0, &home);
    assert(waypoint_write(&db, WP_CLEAR, 0, NULL) == WP_LOCKED && !erases);
    directory[0] = 0;
    assert(waypoint_open(&db, &io) == WP_LOCKED && db.count == 0);

    reset();
    struct tsp_io unguarded = io;
    unguarded.ownership_approved = 0;
    assert(waypoint_open(&db, &unguarded) == WP_LOCKED && !db.count);
    assert(waypoint_write(&db, WP_APPEND, 0, &home) == WP_LOCKED && !erases && !programs);
    assert(waypoint_open(&db, &io) == WP_OK);
    for (unsigned i = 0; i < WP_MAX; ++i) assert(waypoint_write(&db, WP_APPEND, 0, &home) == WP_OK);
    assert(waypoint_write(&db, WP_APPEND, 0, &home) == WP_FULL);
    assert(waypoint_open(&db, &io) == WP_OK && db.count == WP_MAX);
    check(&db, WP_MAX - 1, &home);

    puts("Waypoints: persistence, edits, capacity, directory protection and interrupted saves passed.");
    return 0;
}
