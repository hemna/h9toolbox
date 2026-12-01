#ifndef RADIO_BATTERY_H
#define RADIO_BATTERY_H

unsigned radio_battery_percent(unsigned centivolts);

/* Stock's battery rectangle ends at (x + width, y + height), inclusive.
 * Return zero to let stock draw its icon when the voltage or area is invalid. */
int radio_battery_draw(unsigned x, unsigned y, unsigned width, unsigned height);

#endif
