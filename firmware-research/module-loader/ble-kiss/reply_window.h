#ifndef H9_KISS_REPLY_WINDOW_H
#define H9_KISS_REPLY_WINDOW_H
#include <stdint.h>

/* Final 24 bytes of the boot-cleared native KISS reservation. Only the
 * normal radio task arms a window, after a frame has reached the modem. */
#define H9_REPLY_RAM 0x298e8u
struct h9_reply_window {
    uint32_t started, frequency, connection;
    uint16_t stock_mode;
    uint8_t pending, side, af_muted;
};
#ifndef H9_REPLY
#define H9_REPLY ((volatile struct h9_reply_window *)H9_REPLY_RAM)
#endif
#endif
