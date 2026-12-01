#ifndef ROBOT36_AUDIO_H
#define ROBOT36_AUDIO_H

#include <stdint.h>

enum { ROBOT36_AUDIO_PA1, ROBOT36_AUDIO_MIC, ROBOT36_AUDIO_INPUTS };

enum robot36_audio_error {
    ROBOT36_AUDIO_OK,
    ROBOT36_AUDIO_BT_ON,
    ROBOT36_AUDIO_PIN_OUTPUT,
    ROBOT36_AUDIO_ADC_UNINITIALIZED,
    ROBOT36_AUDIO_ADC_BUSY,
    ROBOT36_AUDIO_NO_MEMORY,
    ROBOT36_AUDIO_MIC_CAPLESS,
    ROBOT36_AUDIO_DMA_START,
};

/* Initializes the capture state when entering the module, before starting DMA. */
void robot36_audio_init(void);
/* Select the stock line input or microphone while capture is stopped. */
void robot36_audio_select(unsigned input);
/* Actual sampling rate on success, zero if the hardware is unavailable. */
unsigned robot36_audio_start(void);
/* Reason for the last unsuccessful start, or ROBOT36_AUDIO_OK. */
enum robot36_audio_error robot36_audio_last_error(void);
/* Nonblocking. Returns the number of samples or -1 after a discontinuity. */
int robot36_audio_read(int16_t *pcm, unsigned capacity);
/* Removes the stock interrupt callback before releasing its buffers. */
void robot36_audio_stop(void);

#endif
