#ifndef H9_SSTV_STORE_H
#define H9_SSTV_STORE_H

#include <stdint.h>

enum {
    H9_SSTV_SLOT_COUNT = 6,
    H9_SSTV_WIDTH = 160,
    H9_SSTV_HEIGHT = 120,
    H9_SSTV_PAGE_BYTES = 256,
    H9_SSTV_SLOT_BYTES = 0xA000,
    H9_SSTV_START = 0x3B6000
};

/* One active capture per app. A restart discards the prior capture handle.
 * A partially written slot remains reserved until explicitly cleared. */
struct h9_sstv_capture {
    uint32_t crc;
    unsigned slot, rows, written, claimed;
    uint32_t page[2 * H9_SSTV_PAGE_BYTES / sizeof(uint32_t)];
};

enum { H9_SSTV_ROW_DATA = 1, H9_SSTV_ROW_BLANK = 2 };

/* Begin, row, flush, and finish return nonzero on success. Read returns
 * DATA, BLANK for missing lower rows (filled black), or 0 on failure.
 * List returns a bit mask of slots with at least one recoverable row. */
struct h9_sstv_storage_ops {
    int (*begin)(struct h9_sstv_capture *);
    int (*row)(struct h9_sstv_capture *, const uint16_t *);
    int (*finish)(struct h9_sstv_capture *);
    unsigned (*list)(void);
    int (*read)(unsigned slot, unsigned row, uint16_t *);
    int (*flush)(struct h9_sstv_capture *);
};

extern const struct h9_sstv_storage_ops h9_sstv_storage;

/* Begin only reads flash. Row queues data, then flush writes at most one
 * page or checkpoint. The first flush claims the slot. Finish drains
 * pending pages, including a padded page on an interrupted image. */
int sstv_store_begin(struct h9_sstv_capture *);
int sstv_store_row(struct h9_sstv_capture *, const uint16_t *);
int sstv_store_flush(struct h9_sstv_capture *);
int sstv_store_finish(struct h9_sstv_capture *);
unsigned sstv_store_list(void);
int sstv_store_read(unsigned slot, unsigned row, uint16_t *);

#endif
