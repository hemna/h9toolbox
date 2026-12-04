#ifndef RADIO_SPECTRUM_UI_H
#define RADIO_SPECTRUM_UI_H

#include <stdint.h>

enum { RADIO_SPECTRUM_BINS = 80 };

/* The sweep frequencies, step, requested center and selected span use 10 Hz units. */
void radio_spectrum_draw(const uint16_t *levels, const uint16_t *peaks, unsigned start,
                         unsigned step, unsigned center, unsigned peak, unsigned listening,
                         unsigned span, const char *draft, unsigned invalid);

#endif
