/* PICTURE VIEWER. Based on dkxce's DKXCEPIC from TDH9Apps (MIT).
 * Existing custom packs are read-only. A game upload can own the font tail,
 * so check its directory before displaying pack contents. Saved Robot 36
 * images are read through the firmware's validated storage interface. */
#include "app_theme.h"
#include "../aprs/aprs_resident_config.h"
#include "../../resident-service/sstv_store.h"

enum {
    LOGO_ADDRESS = 0xA00000,
    PACK_ADDRESS = 0x717000,
    PACK_END = 0x800000,
    PACK_HEADER_BYTES = 8,
    IMAGE_BYTES = H9_WIDTH * H9_HEIGHT * 2,
    MAX_PACK_IMAGES = (PACK_END - PACK_ADDRESS - PACK_HEADER_BYTES) / IMAGE_BYTES,
    GAME_DIR = 0xA1F000,
    SECTOR_BYTES = 4096,
    LCD_CHUNK = 128,
    SSTV_CHUNK_PIXELS = 32,
};

_Static_assert(IMAGE_BYTES % LCD_CHUNK == 0, "full-screen transfer chunks");
_Static_assert((unsigned)H9_SSTV_WIDTH == (unsigned)H9_WIDTH &&
               H9_SSTV_WIDTH % SSTV_CHUNK_PIXELS == 0, "SSTV row transfer chunks");

static unsigned erased(const uint32_t *words, unsigned count)
{
    for (unsigned i = 0; i < count; ++i) if (words[i] != UINT32_MAX) return 0;
    return 1;
}

/* H9DATA01 records allocations before the first data write. Account for any
 * checked directory even if the completion marker is absent, and treat an
 * unrecognized directory as claimed. */
static unsigned pack_range_clear(const struct h9_api *api, uint32_t pack_end)
{
    uint32_t dir[32];
    api->read(dir, GAME_DIR, sizeof dir);
    if (erased(dir, sizeof dir / sizeof dir[0])) {
        for (unsigned off = sizeof dir; off < SECTOR_BYTES; off += sizeof dir) {
            api->read(dir, GAME_DIR + off, sizeof dir);
            if (!erased(dir, sizeof dir / sizeof dir[0])) return 0;
        }
        return 1;
    }

    uint32_t count = dir[20];
    if (dir[0] != 0x41443948u || dir[1] != 0x31304154u || dir[2] != 1 || !count || count > 3)
        return 0;
    const uint8_t *bytes = (const uint8_t *)dir;
    unsigned crc_at = 84 + 8 * count;
    uint16_t crc = 0;
    for (unsigned i = 0; i < crc_at; ++i) {
        crc ^= (uint16_t)bytes[i] << 8;
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (uint16_t)((crc << 1) ^ ((crc & 0x8000u) ? 0x1021u : 0));
    }
    if (crc != (bytes[crc_at] | bytes[crc_at + 1] << 8)) return 0;

    uint32_t total = 0;
    for (unsigned i = 0; i < count; ++i) {
        uint32_t start = dir[21 + 2 * i], length = dir[22 + 2 * i];
        uint32_t end = start + length;
        if (end <= start || (start & (SECTOR_BYTES - 1))) return 0;
        if (!((start >= 0xA20000u && end <= 0xCC0000u) ||
              (start >= PACK_ADDRESS && end <= PACK_END) ||
              (start >= 0x3A7000u && end <= 0x400000u))) return 0;
        if (start < pack_end && end > PACK_ADDRESS) return 0;
        total += length;
    }
    return total == dir[3];
}

static unsigned packed_images(const struct h9_api *api)
{
    uint8_t header[PACK_HEADER_BYTES];
    static const char magic[] = "DKXCEPI";
    api->read(header, PACK_ADDRESS, sizeof header);
    for (unsigned i = 0; i < sizeof magic - 1; ++i) if (header[i] != magic[i]) return 0;
    unsigned count = header[sizeof header - 1];
    if (!count || count > MAX_PACK_IMAGES) return 0;
    return pack_range_clear(api, PACK_ADDRESS + PACK_HEADER_BYTES + count * IMAGE_BYTES) ? count : 0;
}

/* Boot and packed images have the LCD's big-endian byte order and fill the
 * whole display. Stream them as DKXCEPIC did, without an image-sized buffer. */
static void draw_full_image(const struct h9_api *api, uint32_t address)
{
    uint32_t buffer[LCD_CHUNK / sizeof(uint32_t)];
    h9_lcd_window(0, 0, H9_WIDTH - 1, H9_HEIGHT - 1);
    for (unsigned offset = 0; offset < IMAGE_BYTES; offset += sizeof buffer) {
        api->read(buffer, address + offset, sizeof buffer);
        h9_lcd_write(buffer, sizeof buffer);
    }
}

static const struct h9_sstv_storage_ops *saved_images(const struct h9_api *loader)
{
#ifdef H9_RESIDENT_TX
    const struct h9_runtime_api *runtime = aprs_runtime(loader);
    if (runtime && (loader->resident->features & H9_RUNTIME_SSTV) && runtime->sstv &&
        runtime->sstv->list && runtime->sstv->read) return runtime->sstv;
#else
    (void)loader;
#endif
    return 0;
}

static void draw_sstv(const struct h9_sstv_storage_ops *storage, unsigned slot)
{
    char footer[] = "SSTV 1   UP/DN   BACK";
    footer[5] += (char)slot;
    const char *status = footer;
    uint16_t pixels[H9_SSTV_WIDTH] __attribute__((aligned(4)));
    uint8_t buffer[SSTV_CHUNK_PIXELS * 2];
    unsigned row;
    h9_lcd_window(0, 0, H9_WIDTH - 1, H9_SSTV_HEIGHT - 1);
    for (row = 0; row < H9_SSTV_HEIGHT; ++row) {
        int result = storage->read(slot, row, pixels);
        if (result != H9_SSTV_ROW_DATA) {
            status = result == H9_SSTV_ROW_BLANK ? "PARTIAL SSTV  UP/DN  BACK" : "READ FAILED  UP/DN  BACK";
            break;
        }
        for (unsigned x = 0; x < H9_SSTV_WIDTH; x += SSTV_CHUNK_PIXELS) {
            for (unsigned p = 0; p < SSTV_CHUNK_PIXELS; ++p) {
                uint16_t color = pixels[x + p];
                buffer[2 * p] = (uint8_t)(color >> 8);
                buffer[2 * p + 1] = (uint8_t)color;
            }
            h9_lcd_write(buffer, sizeof buffer);
        }
    }
    gfx_fill(0, row, H9_WIDTH, H9_HEIGHT - row, UI_BG);
    gfx_text(UI_LEFT, H9_SSTV_HEIGHT, status, UI_CELLS, 1, UI_HINT, UI_BG);
}

unsigned module_main(const struct h9_api *api, unsigned self)
{
    (void)self;
    unsigned packed = packed_images(api);
    const struct h9_sstv_storage_ops *storage = saved_images(api);
    unsigned mask = storage ? storage->list() : 0;
    unsigned slots[H9_SSTV_SLOT_COUNT], saved = 0;
    for (unsigned i = 0; i < H9_SSTV_SLOT_COUNT; ++i)
        if (mask & (1u << i)) slots[saved++] = i;

    unsigned current = 0, logo = packed + saved;
    for (;;) {
        if (current < packed)
            draw_full_image(api, PACK_ADDRESS + PACK_HEADER_BYTES + current * IMAGE_BYTES);
        else if (current < logo)
            draw_sstv(storage, slots[current - packed]);
        else
            draw_full_image(api, LOGO_ADDRESS);

        unsigned key;
        do {
            gfx_wait_release();
            key = gfx_wait_key();
            if (key == H9_KEY_BACK) {
                gfx_wait_release();
                return 0;
            }
        } while (!logo || (key != H9_KEY_UP && key != H9_KEY_DOWN));
        if (key == H9_KEY_UP) current = current ? current - 1 : logo;
        else current = current == logo ? 0 : current + 1;
    }
}
