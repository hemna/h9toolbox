#include "sstv_store.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

enum { DIR = 0xA1F000, NOR_SECTOR = 4096 };
static uint8_t slot_area[H9_SSTV_SLOT_COUNT * H9_SSTV_SLOT_BYTES];
static uint8_t directory[NOR_SECTOR];
static unsigned ready, writes;
static uint32_t dropped, last_address;

static void mock_read(void *dst, uint32_t address, unsigned size)
{
    if (address >= DIR && address + size <= DIR + sizeof directory) {
        memcpy(dst, directory + address - DIR, size);
    } else {
        assert(address >= H9_SSTV_START && address + size <= H9_SSTV_START + sizeof slot_area);
        memcpy(dst, slot_area + address - H9_SSTV_START, size);
    }
}

static void mock_program(const void *src, uint32_t address, unsigned size)
{
    assert(address >= H9_SSTV_START && address + size <= H9_SSTV_START + sizeof slot_area);
    assert((address & (H9_SSTV_PAGE_BYTES - 1)) + size <= H9_SSTV_PAGE_BYTES);
    last_address = address;
    ++writes;
    if (address == dropped) return;
    uint8_t *dst = slot_area + address - H9_SSTV_START;
    const uint8_t *p = src;
    for (unsigned i = 0; i < size; ++i) {
        assert(dst[i] == UINT8_MAX);
        dst[i] &= p[i];
    }
}

#define SSTV_NOR_READY ready
#define SSTV_NOR_READ mock_read
#define SSTV_NOR_PROGRAM mock_program
#include "sstv_store.c"

static void reset_nor(void)
{
    memset(directory, 0xff, sizeof directory);
    memset(slot_area, 0xff, sizeof slot_area);
    writes = last_address = dropped = 0;
    ready = 1;
}

static void word(unsigned offset, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i) directory[offset + i] = value >> (8 * i);
}

static void legacy_allocation(uint32_t start, uint32_t size)
{
    memcpy(directory, "H9DATA01", 8);
    word(8, 1);
    word(12, size + 1);
    word(80, 2);
    word(84, 0xA20000);
    word(88, 1);
    word(92, start);
    word(96, size);
    uint16_t crc = 0;
    for (unsigned i = 0; i < 100; ++i) {
        crc ^= (uint16_t)directory[i] << 8;
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (uint16_t)((crc << 1) ^ ((crc & 0x8000u) ? 0x1021u : 0));
    }
    directory[100] = crc;
    directory[101] = crc >> 8;
}

static void pixels_for_row(uint16_t *pixels, unsigned row)
{
    for (unsigned i = 0; i < H9_SSTV_WIDTH; ++i)
        pixels[i] = (uint16_t)(row * 257 + 3 * i + 0xB568);
}

static void queue_row(struct h9_sstv_capture *c, unsigned y, unsigned flushes)
{
    uint16_t pixels[H9_SSTV_WIDTH];
    pixels_for_row(pixels, y);
    assert(h9_sstv_storage.row(c, pixels));
    for (unsigned i = 0; i < flushes; ++i) {
        unsigned before = writes;
        assert(h9_sstv_storage.flush(c));
        assert(writes <= before + 1);
    }
}

static void queue_image(struct h9_sstv_capture *c)
{
    for (unsigned y = 0; y < H9_SSTV_HEIGHT; ++y)
        queue_row(c, y, y + 1 == H9_SSTV_HEIGHT ? 0 : 4);
}

static void ownership(void)
{
    struct h9_sstv_capture cap;
    reset_nor();
    ready = 0;
    assert(!sstv_store_begin(&cap) && !sstv_store_list() && !writes);
    ready = 1;
    assert(sstv_store_begin(&cap) && cap.slot == 0 && !writes);
    /* Losing power before a first line leaves a reusable slot. */
    assert(sstv_store_begin(&cap) && cap.slot == 0 && !writes);
    slot_area[SLOT - 1] = 0;
    assert(sstv_store_begin(&cap) && cap.slot == 1 && !writes);
    reset_nor();
    directory[SECTOR - 1] = 0;
    assert(!sstv_store_begin(&cap) && !writes);
    reset_nor();
    /* The extents are valid even with no COMPLETE marker yet, and a
     * size crossing the boundary by one byte still claims the next sector. */
    legacy_allocation(H9_SSTV_START + 0x2000, H9_SSTV_SLOT_BYTES - 0x2000 + 1);
    assert(sstv_store_begin(&cap) && cap.slot == 2 && !writes);
    directory[91] ^= 1;
    assert(!sstv_store_begin(&cap) && !writes);
}

static void assert_row(unsigned slot, unsigned y, int status)
{
    uint16_t pixels[H9_SSTV_WIDTH], expected[H9_SSTV_WIDTH] = {0};
    memset(pixels, 0xff, sizeof pixels);
    assert(h9_sstv_storage.read(slot, y, pixels) == status);
    if (status == H9_SSTV_ROW_DATA) pixels_for_row(expected, y);
    assert(!memcmp(pixels, expected, sizeof pixels));
}

static void survive_power_loss(void)
{
    struct h9_sstv_capture cap, stale;
    uint16_t pixels[H9_SSTV_WIDTH] = {0};
    reset_nor();
    assert(h9_sstv_storage.begin(&cap) && h9_sstv_storage.begin(&stale));
    assert(!writes && !h9_sstv_storage.finish(&cap));
    queue_row(&cap, 0, 1);
    assert(writes == 1 && last_address == H9_SSTV_START && cap.written == 0);
    assert(h9_sstv_storage.row(&stale, pixels) && !h9_sstv_storage.flush(&stale));
    assert(h9_sstv_storage.flush(&cap) && h9_sstv_storage.flush(&cap));
    assert(!h9_sstv_storage.list() && !h9_sstv_storage.read(0, 0, pixels));
    queue_row(&cap, 1, 1);
    assert(!h9_sstv_storage.list());
    assert(h9_sstv_storage.flush(&cap));
    /* Power lost with 512 committed bytes: one of the two captured rows. */
    assert(h9_sstv_storage.list() == 1);
    assert_row(0, 0, H9_SSTV_ROW_DATA);
    assert_row(0, 1, H9_SSTV_ROW_BLANK);
    assert_row(0, H9_SSTV_HEIGHT - 1, H9_SSTV_ROW_BLANK);
    assert(h9_sstv_storage.begin(&cap) && cap.slot == 1);
    assert(h9_sstv_storage.list() == 1);
    /* An orderly exit preserves the last incomplete NOR page. */
    queue_row(&cap, 0, 0);
    assert(h9_sstv_storage.finish(&cap));
    assert(h9_sstv_storage.list() == 3);
    assert_row(1, 0, H9_SSTV_ROW_DATA);
    assert_row(1, 1, H9_SSTV_ROW_BLANK);
}

static void write_failure(void)
{
    struct h9_sstv_capture cap;
    reset_nor();
    assert(sstv_store_begin(&cap));
    queue_row(&cap, 0, 3);
    queue_row(&cap, 1, 2);
    assert(sstv_store_list() == 1);
    queue_row(&cap, 2, 0);
    dropped = H9_SSTV_START + 3 * PAGE;
    assert(sstv_store_flush(&cap) && !sstv_store_flush(&cap));
    assert(!sstv_store_finish(&cap) && sstv_store_list() == 1);
    assert_row(0, 0, H9_SSTV_ROW_DATA);
    assert_row(0, 1, H9_SSTV_ROW_BLANK);

    assert(sstv_store_begin(&cap) && cap.slot == 1);
    queue_row(&cap, 0, 3);
    queue_row(&cap, 1, 1);
    dropped = checksum_address(address(1), PAGE);
    assert(!sstv_store_flush(&cap) && sstv_store_list() == 1);
    unsigned before = writes;
    assert(!sstv_store_flush(&cap) && writes == before);
    /* Corruption of either part of a recorded page makes it unreadable. */
    slot_area[PAGE + 123] = 0;
    assert(!sstv_store_list());
    uint16_t pixels[H9_SSTV_WIDTH];
    assert(!sstv_store_read(0, 0, pixels));
}

static void legacy_image(void)
{
    reset_nor();
    struct header old = { { MAGIC0, MAGIC1 }, 0xbd7294e6, 0x428d6b19, DONE };
    memcpy(slot_area, &old, sizeof old);
    for (unsigned y = 0; y < H9_SSTV_HEIGHT; ++y) {
        uint16_t pixels[H9_SSTV_WIDTH];
        pixels_for_row(pixels, y);
        memcpy(slot_area + PAGE + y * ROW_BYTES, pixels, sizeof pixels);
    }
    assert(sstv_store_list() == 1);
    assert_row(0, H9_SSTV_HEIGHT - 1, H9_SSTV_ROW_DATA);
    slot_area[PAGE + 123] = 0;
    assert(!sstv_store_list());
}

static void fill_storage(void)
{
    struct h9_sstv_capture cap;
    reset_nor();
    for (unsigned slot = 0; slot < H9_SSTV_SLOT_COUNT; ++slot) {
        assert(sstv_store_begin(&cap) && cap.slot == slot);
        queue_image(&cap);
        assert(sstv_store_finish(&cap));
        assert_row(slot, H9_SSTV_HEIGHT - 1, H9_SSTV_ROW_DATA);
    }
    unsigned programs = writes;
    assert(!sstv_store_begin(&cap) && writes == programs);
    assert(sstv_store_list() == (1u << H9_SSTV_SLOT_COUNT) - 1);
}

int main(void)
{
    ownership();
    survive_power_loss();
    legacy_image();
    write_failure();
    fill_storage();
    puts("SSTV storage: full and partial images, power loss, torn writes, and legacy ownership passed.");
    return 0;
}
