#include "robot36_gallery.h"
#include "../../resident-service/sstv_store.h"
#include "app_theme.h"

void robot36_gallery(const struct h9_sstv_storage_ops *storage)
{
    unsigned mask = storage->list();
    gfx_wait_release();
    if (!mask) {
        gfx_fill(0, 0, H9_WIDTH, H9_HEIGHT, UI_BG);
        gfx_text(UI_LEFT, 36, "NO SAVED IMAGES", UI_CELLS, 1, UI_TEXT, UI_BG);
        while (gfx_wait_key() != H9_KEY_BACK) {}
        return;
    }

    unsigned slot = H9_SSTV_SLOT_COUNT - 1;
    while (!(mask & (1u << slot))) --slot;
    for (;;) {
        char footer[] = "IMAGE 1  UP/DN  BACK";
        footer[6] += (char)slot;
        const char *message = footer;
        uint16_t pixels[H9_SSTV_WIDTH] __attribute__((aligned(4)));
        unsigned row;
        for (row = 0; row < H9_SSTV_HEIGHT; ++row) {
            int result = storage->read(slot, row, pixels);
            if (result == H9_SSTV_ROW_DATA) {
                robot36_draw_row(row, pixels);
                continue;
            }
            message = "PARTIAL  UP/DN  BACK";
            if (!result) {
                row = 0;
                message = "READ FAILED";
            }
            break;
        }
        if (row < H9_SSTV_HEIGHT)
            gfx_fill(0, row, H9_WIDTH, H9_SSTV_HEIGHT - row, UI_BG);
        robot36_status(message, UI_HINT);

        unsigned key;
        do {
            key = gfx_wait_key();
            if (key == H9_KEY_BACK) return;
        } while (key != H9_KEY_UP && key != H9_KEY_DOWN);

        do {
            if (key == H9_KEY_UP) slot = slot ? slot - 1 : H9_SSTV_SLOT_COUNT - 1;
            else if (++slot == H9_SSTV_SLOT_COUNT) slot = 0;
        } while (!(mask & (1u << slot)));
        gfx_wait_release();
    }
}
