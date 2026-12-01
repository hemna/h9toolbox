#ifndef H9_ROBOT36_GALLERY_H
#define H9_ROBOT36_GALLERY_H

#include <stdint.h>

struct h9_sstv_storage_ops;

void robot36_gallery(const struct h9_sstv_storage_ops *storage);
void robot36_draw_row(unsigned row, const uint16_t *pixels);
void robot36_status(const char *text, uint16_t color);

#endif
