#include "sstv_store.h"

enum {
    PAGE = H9_SSTV_PAGE_BYTES, SLOT = H9_SSTV_SLOT_BYTES,
    SLOTS = H9_SSTV_SLOT_COUNT, ALL_SLOTS = (1u << SLOTS) - 1,
    END = H9_SSTV_START + SLOTS * SLOT,
    ROW_BYTES = 2 * H9_SSTV_WIDTH, IMAGE_BYTES = ROW_BYTES * H9_SSTV_HEIGHT,
    QUEUE_BYTES = 2 * PAGE, GAME_DIRECTORY = 0xA1F000, SECTOR = 4096,
    MAGIC0 = 0x53533948, MAGIC1 = 0x31305654, MAGIC2 = 0x32305654, DONE = 0x454E4F44
};
enum { UNCLAIMED, CLAIMED, CHECKPOINT };
enum { JOURNAL = PAGE + IMAGE_BYTES };
struct checksum { uint32_t value, inverse; };
_Static_assert(IMAGE_BYTES % PAGE == 0 &&
               JOURNAL + IMAGE_BYTES / PAGE * sizeof(struct checksum) <= SLOT, "SSTV flash layout");
_Static_assert(H9_SSTV_START % SECTOR == 0 && SLOT % SECTOR == 0 &&
               END <= 0x3F6000, "SSTV slots must stay in the reserved voice tail");

#ifndef SSTV_NOR_READY
#define SSTV_NOR_READY (*(const volatile uint16_t *)0x12234u == 0x5AA5u)
#define SSTV_NOR_READ ((void (*)(void *, uint32_t, unsigned))0x01E4FF22u)
#define SSTV_NOR_PROGRAM ((void (*)(const void *, uint32_t, unsigned))0x01E5006Eu)
#endif

/* H9SSTV01: image CRC and complement, then a final DONE commit word.
 * H9SSTV02: marker only, with checksums in the tail after the image. */
struct header {
    uint32_t magic[2], crc, inverse, done;
};

static uint32_t address(unsigned slot)
{
    return H9_SSTV_START + slot * SLOT;
}

static unsigned blank(const uint32_t *p, unsigned n)
{
    for (unsigned i = 0; i < n; ++i) if (p[i] != UINT32_MAX) return 0;
    return 1;
}

static unsigned erased(uint32_t at, unsigned bytes)
{
    uint32_t page[PAGE / sizeof(uint32_t)];
    for (unsigned offset = 0; offset < bytes; offset += PAGE) {
        SSTV_NOR_READ(page, at + offset, PAGE);
        if (!blank(page, sizeof page / sizeof page[0])) return 0;
    }
    return 1;
}

static unsigned valid_header(const struct header *h)
{
    return h->magic[0] == MAGIC0 && h->magic[1] == MAGIC1 &&
        h->inverse == ~h->crc && h->done == DONE;
}

/* Match the legacy game's directory format including incomplete uploads.
 * An unknown nonblank directory denies the whole area. Valid allocations
 * reserve all touched sectors, even when their payload is still erased. */
static unsigned available_slots(void)
{
    uint32_t page[PAGE / sizeof(uint32_t)];
    SSTV_NOR_READ(page, GAME_DIRECTORY, PAGE);
    if (blank(page, sizeof page / sizeof page[0]))
        return erased(GAME_DIRECTORY + PAGE, SECTOR - PAGE) ? ALL_SLOTS : 0;

    unsigned count = page[20];
    if (page[0] != 0x41443948u || page[1] != 0x31304154u ||
        page[2] != 1 || count == 0 || count > 3) return 0;
    unsigned crc_bytes = 84 + 8 * count;
    const uint8_t *p = (const uint8_t *)page;
    uint16_t crc = 0;
    for (unsigned i = 0; i < crc_bytes; ++i) {
        crc ^= (uint16_t)p[i] << 8;
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (uint16_t)((crc << 1) ^ ((crc & 0x8000u) ? 0x1021u : 0));
    }
    if (crc != (p[crc_bytes] | p[crc_bytes + 1] << 8)) return 0;

    unsigned mask = ALL_SLOTS;
    uint32_t total = 0;
    for (unsigned i = 0; i < count; ++i) {
        uint32_t start = page[21 + 2 * i], length = page[22 + 2 * i];
        uint32_t limit = start + length;
        /* All allowed endpoints and slot bounds are sector-aligned, so
         * the overlap test also counts a partial final allocation sector. */
        if (limit <= start || (start & (SECTOR - 1))) return 0;
        if (!((start >= 0xA20000u && limit <= 0xCC0000u) ||
              (start >= 0x717000u && limit <= 0x800000u) ||
              (start >= 0x3A7000u && limit <= 0x400000u))) return 0;
        for (unsigned s = 0; s < SLOTS; ++s) {
            uint32_t base = address(s);
            if (start < base + SLOT && limit > base) mask &= ~(1u << s);
        }
        total += length;
    }
    return total == page[3] ? mask : 0;
}

static uint32_t crc_page(uint32_t crc, const uint32_t *words)
{
    const uint8_t *p = (const uint8_t *)words;
    for (unsigned i = 0; i < PAGE; ++i) {
        crc ^= p[i];
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
    }
    return crc;
}

static uint32_t checksum_address(uint32_t base, unsigned offset)
{
    return base + JOURNAL + offset / PAGE * sizeof(struct checksum);
}

/* CRC and its complement detect a torn checkpoint. The page must also
 * match its checksum; its bytes alone cannot identify a completed write. */
static unsigned checked_page(uint32_t base, unsigned offset)
{
    struct checksum stamp;
    SSTV_NOR_READ(&stamp, checksum_address(base, offset), sizeof stamp);
    if (stamp.value != ~stamp.inverse) return 0;
    uint32_t page[PAGE / sizeof(uint32_t)];
    SSTV_NOR_READ(page, base + PAGE + offset, PAGE);
    return stamp.value == crc_page(UINT32_MAX, page);
}

static unsigned saved_rows(uint32_t base)
{
    struct header h;
    SSTV_NOR_READ(&h, base, sizeof h);
    if (h.magic[0] != MAGIC0) return 0;
    if (h.magic[1] == MAGIC2) {
        unsigned offset = 0;
        while (offset < IMAGE_BYTES && checked_page(base, offset)) offset += PAGE;
        return offset / ROW_BYTES;
    }
    if (!valid_header(&h)) return 0;
    uint32_t page[PAGE / sizeof(uint32_t)], crc = UINT32_MAX;
    for (unsigned offset = 0; offset < IMAGE_BYTES; offset += PAGE) {
        SSTV_NOR_READ(page, base + PAGE + offset, PAGE);
        crc = crc_page(crc, page);
    }
    return h.crc == ~crc ? H9_SSTV_HEIGHT : 0;
}

int sstv_store_begin(struct h9_sstv_capture *c)
{
    c->slot = SLOTS;
    if (!SSTV_NOR_READY) return 0;
    unsigned mask = available_slots();
    for (unsigned slot = 0; slot < SLOTS; ++slot) {
        if ((mask & (1u << slot)) && erased(address(slot), SLOT)) {
            c->slot = slot;
            c->rows = c->written = c->claimed = 0;
            return 1;
        }
    }
    return 0;
}

int sstv_store_row(struct h9_sstv_capture *c, const uint16_t *pixels)
{
    unsigned offset = c->rows * ROW_BYTES;
    if (c->slot >= SLOTS || c->rows >= H9_SSTV_HEIGHT ||
        c->written > offset || offset - c->written > QUEUE_BYTES - ROW_BYTES) return 0;
    uint8_t *queue = (uint8_t *)c->page;
    const uint8_t *p = (const uint8_t *)pixels;
    for (unsigned i = 0; i < ROW_BYTES; ++i)
        queue[(offset + i) & (QUEUE_BYTES - 1)] = p[i];
    ++c->rows;
    return 1;
}

static int flush(struct h9_sstv_capture *c, unsigned end)
{
    if (c->slot >= SLOTS || end > IMAGE_BYTES || !SSTV_NOR_READY) return 0;
    uint32_t base = address(c->slot);
    if (c->claimed == CHECKPOINT) {
        uint32_t offset = c->written - PAGE, page[PAGE / sizeof(uint32_t)];
        SSTV_NOR_READ(page, base + PAGE + offset, PAGE);
        if (crc_page(UINT32_MAX, page) != c->crc) goto failed_page;
        struct checksum stamp = { c->crc, ~c->crc };
        uint32_t dst = checksum_address(base, offset);
        SSTV_NOR_PROGRAM(&stamp, dst, sizeof stamp);
        SSTV_NOR_READ(&stamp, dst, sizeof stamp);
        if (stamp.value != c->crc || stamp.inverse != ~c->crc) goto failed_page;
        c->claimed = CLAIMED;
        return 1;
    }
    if (c->written + PAGE > end) return 1;
    if (c->claimed == UNCLAIMED) {
        struct header h;
        const uint32_t claim[2] = { MAGIC0, MAGIC2 };
        if (!(available_slots() & (1u << c->slot)) || !erased(base, PAGE)) return 0;
        SSTV_NOR_PROGRAM(claim, base, sizeof claim);
        SSTV_NOR_READ(&h, base, sizeof h);
        c->claimed = h.magic[0] == MAGIC0 && h.magic[1] == MAGIC2 ? CLAIMED : UNCLAIMED;
        return c->claimed;
    }

    const uint32_t *page = c->page + ((c->written & (QUEUE_BYTES - 1)) / sizeof(uint32_t));
    SSTV_NOR_PROGRAM(page, base + PAGE + c->written, PAGE);
    c->crc = crc_page(UINT32_MAX, page);
    c->written += PAGE;
    c->claimed = CHECKPOINT;
    return 1;

failed_page:
    /* A second call must never program a possibly torn checkpoint again. */
    c->slot = SLOTS;
    return 0;
}

int sstv_store_flush(struct h9_sstv_capture *c)
{
    return flush(c, c->rows * ROW_BYTES);
}

int sstv_store_finish(struct h9_sstv_capture *c)
{
    if (c->slot >= SLOTS || c->rows == 0 || c->rows > H9_SSTV_HEIGHT) return 0;
    unsigned end = c->rows * ROW_BYTES;
    unsigned padded = (end + PAGE - 1) & ~(PAGE - 1u);
    uint8_t *queue = (uint8_t *)c->page;
    for (unsigned offset = end; offset < padded; ++offset)
        queue[offset & (QUEUE_BYTES - 1)] = 0xff;
    while (c->written < padded || c->claimed == CHECKPOINT)
        if (!flush(c, padded)) return 0;
    c->slot = SLOTS;
    return 1;
}

unsigned sstv_store_list(void)
{
    if (!SSTV_NOR_READY) return 0;
    unsigned allowed = available_slots(), present = 0;
    for (unsigned slot = 0; slot < SLOTS; ++slot) {
        if ((allowed & (1u << slot)) && saved_rows(address(slot))) present |= 1u << slot;
    }
    return present;
}

int sstv_store_read(unsigned slot, unsigned row, uint16_t *pixels)
{
    if (slot >= SLOTS || row >= H9_SSTV_HEIGHT || !SSTV_NOR_READY) return 0;
    struct header h;
    uint32_t base = address(slot);
    SSTV_NOR_READ(&h, base, sizeof h);
    if (h.magic[0] == MAGIC0 && h.magic[1] == MAGIC2) {
        unsigned start = row * ROW_BYTES, end = start + ROW_BYTES;
        for (unsigned offset = start & ~(PAGE - 1u); offset < end; offset += PAGE) {
            if (checked_page(base, offset)) continue;
            if (!row) return 0;
            for (unsigned x = 0; x < H9_SSTV_WIDTH; ++x) pixels[x] = 0;
            return H9_SSTV_ROW_BLANK;
        }
    } else if (!valid_header(&h)) {
        return 0;
    }
    SSTV_NOR_READ(pixels, base + PAGE + row * ROW_BYTES, ROW_BYTES);
    return H9_SSTV_ROW_DATA;
}

const struct h9_sstv_storage_ops h9_sstv_storage = {
    sstv_store_begin, sstv_store_row, sstv_store_finish, sstv_store_list,
    sstv_store_read, sstv_store_flush,
};
