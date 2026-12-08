#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "waypoint_store.h"

enum { SECTOR = 4096, GAME_DIRECTORY = 0xA1F000 };
static uint8_t bank[2 * SECTOR], directory[SECTOR], original[SECTOR];
static unsigned programs, erases, fail_at, torn_bytes;

static int read_nor(void *ctx, uint32_t at, void *p, unsigned n)
{
    (void)ctx;
    if (at >= GAME_DIRECTORY && at + n <= GAME_DIRECTORY + SECTOR) {
        memcpy(p, directory + at - GAME_DIRECTORY, n);
    } else if (at >= WP_LEGACY_SECTOR && at + n <= WP_LEGACY_SECTOR + SECTOR) {
        memcpy(p, original + at - WP_LEGACY_SECTOR, n);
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
    memset(original, 0xFF, sizeof original);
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

    /* Cut each write to the alternate bank at every byte, including the
     * two ownership writes, header, both records and final commit. */
    uint8_t saved[sizeof bank];
    memcpy(saved, bank, sizeof saved);
    for (unsigned cut = 1; cut <= 6; ++cut) {
        for (unsigned bytes = 0; bytes < 16; ++bytes) {
            memcpy(bank, saved, sizeof bank);
            assert(waypoint_open(&db, &io) == WP_OK);
            fail_at = programs + cut;
            torn_bytes = bytes;
            assert(waypoint_write(&db, WP_REPLACE, 0, &hut) == WP_IO);
            assert(waypoint_open(&db, &io) == WP_OK && db.count == 2);
            check(&db, 0, &home);
            check(&db, 1, &hut);
            assert(waypoint_write(&db, WP_REPLACE, 0, &hut) == WP_OK);
            check(&db, 0, &hut);
        }
    }

    /* Support a previously stranded V1 save only after explicit recovery.
     * Any unexpected byte in that bank still prevents both repair and erase. */
    for (unsigned n = 1; n < 8; ++n) {
        memcpy(bank, saved, sizeof bank);
        memset(bank, 0xFF, SECTOR);
        memcpy(bank, "H9WAPY01", n);
        assert(waypoint_open(&db, &io) == WP_REPAIRABLE && db.count == 2);
        assert(waypoint_write(&db, WP_CLEAR, 0, NULL) == WP_REPAIRABLE);
        unsigned before = erases;
        bank[32] = 0x12;
        assert(waypoint_recover(&db) == WP_LOCKED && erases == before);
        bank[32] = 0xFF;
        assert(waypoint_recover(&db) == WP_OK && erases == before);
        check(&db, 0, &home);
        assert(waypoint_write(&db, WP_REPLACE, 0, &hut) == WP_OK);
    }
    fail_at = 0;
    assert(waypoint_write(&db, WP_REPLACE, 0, &hut) == WP_OK);
    check(&db, 0, &hut);
    assert(waypoint_write(&db, WP_DELETE, 0, NULL) == WP_OK && db.count == 1);
    check(&db, 0, &hut);
    assert(waypoint_write(&db, WP_CLEAR, 0, NULL) == WP_OK);
    assert(waypoint_open(&db, &io) == WP_OK && db.count == 0);

    /* The very first save has no surviving peer to establish ownership. */
    for (unsigned cut = 1; cut <= 5; ++cut) {
        for (unsigned bytes = 0; bytes < 16; ++bytes) {
            reset();
            assert(waypoint_open(&db, &io) == WP_OK);
            fail_at = cut;
            torn_bytes = bytes;
            assert(waypoint_write(&db, WP_APPEND, 0, &home) == WP_IO);
            assert(waypoint_open(&db, &io) == WP_OK && !db.count);
            assert(waypoint_write(&db, WP_APPEND, 0, &home) == WP_OK);
            check(&db, 0, &home);
        }
    }
    reset();
    bank[SECTOR - 16] = 0x7f; /* even a reservation does not own unrelated body bytes */
    bank[16] = 'X';
    assert(waypoint_open(&db, &io) == WP_LOCKED);
    assert(waypoint_recover(&db) == WP_LOCKED && !erases && !programs);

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

    /* The original sector is always read-only, including record 255. Short
     * upstream names use NUL padding. Copies go through the guarded banks. */
    reset();
    struct waypoint_db legacy;
    struct waypoint old = { "CABIN", -12345678, 178900123 };
    struct waypoint imported = { "CABIN   ", -12345678, 178900123 };
    waypoint_legacy_open(&legacy, &io);
    assert(!legacy.count);
    memcpy(original, "DKXCETRACKSAVES", 15);
    for (unsigned i = 0; i < WP_LEGACY_MAX; ++i)
        memcpy(original + 16 + i * 16, &old, 16);
    uint8_t backup[SECTOR];
    memcpy(backup, original, SECTOR);
    waypoint_legacy_open(&legacy, &io);
    assert(legacy.count == 255);
    check(&legacy, 254, &imported);
    assert(waypoint_open(&db, &io) == WP_OK && db.count == 0);
    assert(waypoint_get(&legacy, 254, &old));
    assert(waypoint_write(&db, WP_APPEND, 0, &old) == WP_OK);
    check(&db, 0, &imported);
    assert(memcmp(original, backup, SECTOR) == 0);
    original[16] = 0; /* upstream displayed this record as an empty label */
    assert(waypoint_get(&legacy, 0, &old) && old.name[0] == '?' && old.lat == imported.lat);
    original[15] = 0;
    waypoint_legacy_open(&legacy, &io);
    assert(!legacy.count);

    puts("Waypoints: persistence, edits, capacity, directory protection and interrupted saves passed.");
    return 0;
}
