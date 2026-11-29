#ifndef ROBOT36_AUDIO_H
#define ROBOT36_AUDIO_H

#include <stdint.h>

enum { ROBOT36_AUDIO_PA1, ROBOT36_AUDIO_MIC, ROBOT36_AUDIO_INPUTS };

/* Initializes the capture state when entering the module, before starting DMA. */
void robot36_audio_init(void);
/* Select the stock line input or microphone while capture is stopped. */
void robot36_audio_select(unsigned input);
/* Actual sampling rate on success, zero if the hardware is unavailable. */
unsigned robot36_audio_start(void);
/* Nonblocking. Returns the number of samples or -1 after a discontinuity. */
int robot36_audio_read(int16_t *pcm, unsigned capacity);
/* Removes the stock interrupt callback before releasing its buffers. */
void robot36_audio_stop(void);

#endif
