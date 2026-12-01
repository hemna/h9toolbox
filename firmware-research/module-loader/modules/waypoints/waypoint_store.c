/* Guarded waypoint snapshots in the unused space after Robot 36's six slots.
 * Each sector holds a header, packed little-endian records and a final commit
 * record. The last verified bank stays intact throughout a write. */
#include "waypoint_store.h"
#include "../../resident-service/sstv_store.h"

enum { GAME_DIRECTORY = 0xA1F000, SECTOR = 4096, COMMIT = SECTOR - 16 };
enum sector_state { EMPTY, PARTIAL, VALID, FOREIGN };
struct sector_info { enum sector_state state; uint32_t generation, count; };
struct header { uint32_t magic[2], generation, count; };
struct commit { uint32_t done, generation, crc, inverse; };

#define MAGIC_0 0x41573948u /* H9WA */
#define MAGIC_1 0x31305950u /* YP01 */
#define DONE 0x454E4F44u

_Static_assert(sizeof(struct waypoint) == 16 && sizeof(struct header) == 16 &&
               sizeof(struct commit) == 16 && 16 + WP_MAX * 16 == COMMIT, "Waypoint format");
_Static_assert(H9_SSTV_START + H9_SSTV_SLOT_COUNT * H9_SSTV_SLOT_BYTES <= WP_SECTOR_A &&
               WP_SECTOR_B + SECTOR <= 0x3F6000, "Waypoint banks overlap live storage");

static int blank(const uint32_t *words, unsigned count)
{
    for (unsigned i = 0; i < count; ++i) if (words[i] != UINT32_MAX) return 0;
    return 1;
}

static uint32_t checksum(uint32_t crc, const void *data)
{
    const uint8_t *p = data;
    for (unsigned i = 0; i < 16; ++i) {
        crc ^= p[i];
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return crc;
}

static int valid_point(const struct waypoint *p)
{
    if (!p || p->lat < -90000000 || p->lat > 90000000 ||
        p->lon < -180000000 || p->lon > 180000000) return 0;
    unsigned any = 0;
    for (unsigned i = 0; i < WP_NAME; ++i) {
        if (p->name[i] < ' ' || p->name[i] > '~') return 0;
        any |= p->name[i] != ' ';
    }
    return any != 0;
}

static int inspect(const struct tsp_io *io, unsigned side, struct sector_info *found)
{
    union { struct header h; struct commit c; struct waypoint p; uint32_t words[4]; } block;
    uint32_t base = io->sector[side];
    if (!io->read(io->ctx, base, &block, sizeof block)) return 0;
    struct header header = block.h;
    unsigned empty = blank(block.words, 4);
    unsigned owned = header.magic[0] == MAGIC_0 && header.magic[1] == MAGIC_1;
    unsigned expected = owned && header.generation && header.count <= WP_MAX;
    if (!empty && !owned) { found->state = FOREIGN; return 1; }

    uint32_t crc = checksum(UINT32_MAX, &header);
    unsigned valid = expected;
    for (unsigned i = 0; i < WP_MAX; ++i) {
        if (!io->read(io->ctx, base + 16 + i * 16, &block, sizeof block)) return 0;
        if (expected && i < header.count) {
            valid &= valid_point(&block.p);
            crc = checksum(crc, &block);
        } else if (!blank(block.words, 4)) {
            if (empty || expected) { found->state = FOREIGN; return 1; }
        }
    }
    if (!io->read(io->ctx, base + COMMIT, &block, sizeof block)) return 0;
    found->state = empty ? (blank(block.words, 4) ? EMPTY : FOREIGN) : PARTIAL;
    if (valid && block.c.done == DONE && block.c.generation == header.generation &&
        block.c.crc == ~crc && block.c.inverse == crc) {
        found->state = VALID;
        found->generation = header.generation;
        found->count = header.count;
    }
    return 1;
}

static enum waypoint_status scan(struct waypoint_db *db, const struct tsp_io *io,
                                 struct sector_info bank[2])
{
    *db = (struct waypoint_db){ .io = io, .active = -1 };
    if (!io || !io->read || io->sector[0] != WP_SECTOR_A || io->sector[1] != WP_SECTOR_B)
        return WP_INVALID;
    enum tsp_result allocation = tsp_check_game_directory(io, GAME_DIRECTORY);
    if (allocation != TSP_OK) return allocation == TSP_IO ? WP_IO : WP_LOCKED;
    if (!inspect(io, 0, &bank[0]) || !inspect(io, 1, &bank[1])) return WP_IO;
    for (int i = 0; i < 2; ++i) {
        if (bank[i].state != VALID) continue;
        if (bank[i].generation == db->generation) {
            db->active = -1;
            db->count = 0;
            return WP_LOCKED;
        }
        if (bank[i].generation > db->generation) {
            db->active = i;
            db->generation = bank[i].generation;
            db->count = bank[i].count;
        }
    }
    return bank[0].state == FOREIGN || bank[1].state == FOREIGN ||
           !io->ownership_approved || !io->erase || !io->program ? WP_LOCKED : WP_OK;
}

enum waypoint_status waypoint_open(struct waypoint_db *db, const struct tsp_io *io)
{
    struct sector_info bank[2];
    return scan(db, io, bank);
}

int waypoint_get(const struct waypoint_db *db, unsigned index, struct waypoint *point)
{
    return db->active >= 0 && index < db->count &&
           db->io->read(db->io->ctx, db->io->sector[db->active] + 16 + index * 16, point, 16) &&
           valid_point(point);
}

static int write_checked(const struct tsp_io *io, uint32_t address, const void *data)
{
    uint32_t check[4];
    if (!io->program(io->ctx, address, data, sizeof check) ||
        !io->read(io->ctx, address, check, sizeof check)) return 0;
    for (unsigned i = 0; i < sizeof check; ++i)
        if (((const uint8_t *)check)[i] != ((const uint8_t *)data)[i]) return 0;
    return 1;
}

enum waypoint_status waypoint_write(struct waypoint_db *db, enum waypoint_operation op,
                                    unsigned index, const struct waypoint *point)
{
    if ((op == WP_APPEND || op == WP_REPLACE) && !valid_point(point)) return WP_INVALID;
    if ((op == WP_REPLACE || op == WP_DELETE) && index >= db->count) return WP_INVALID;
    if (op == WP_APPEND && db->count == WP_MAX) return WP_FULL;
    if (op > WP_CLEAR || db->generation == UINT32_MAX) return WP_LOCKED;

    struct sector_info bank[2], check;
    struct waypoint_db current;
    const struct tsp_io *io = db->io;
    enum waypoint_status result = scan(&current, io, bank);
    if (result != WP_OK) return result;
    if (current.active != db->active || current.generation != db->generation) return WP_LOCKED;

    unsigned target = db->active < 0 ? (bank[0].state == EMPTY ? 0u : 1u) : (unsigned)(1 - db->active);
    uint32_t base = io->sector[target];
    if (bank[target].state != EMPTY && (!io->erase(io->ctx, base) ||
        !inspect(io, target, &check) || check.state != EMPTY)) return WP_IO;

    struct header header = { { MAGIC_0, MAGIC_1 }, db->generation + 1u, db->count };
    if (op == WP_APPEND) ++header.count;
    else if (op == WP_DELETE) --header.count;
    else if (op == WP_CLEAR) header.count = 0;
    if (!write_checked(io, base, &header)) return WP_IO;
    uint32_t crc = checksum(UINT32_MAX, &header);
    for (unsigned i = 0; i < header.count; ++i) {
        struct waypoint previous;
        const struct waypoint *record = point;
        if (!((op == WP_APPEND && i == db->count) || (op == WP_REPLACE && i == index))) {
            if (!waypoint_get(db, i + (op == WP_DELETE && i >= index), &previous)) return WP_IO;
            record = &previous;
        }
        if (!write_checked(io, base + 16 + i * 16, record)) return WP_IO;
        crc = checksum(crc, record);
    }
    struct commit commit = { DONE, header.generation, ~crc, crc };
    if (!write_checked(io, base + COMMIT, &commit) || !inspect(io, target, &check) ||
        check.state != VALID || check.generation != header.generation) return WP_IO;
    db->active = (int)target;
    db->generation = header.generation;
    db->count = header.count;
    return WP_OK;
}
