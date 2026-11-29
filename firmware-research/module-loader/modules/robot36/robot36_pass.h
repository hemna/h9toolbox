#ifndef H9_ROBOT36_PASS_H
#define H9_ROBOT36_PASS_H

#include <stdint.h>

/* .SAT TRACK hands off a single prediction through the module loader.
 * This mailbox sits immediately below SAT_SHARED, outside both modules. */
#define ROBOT36_MODULE_NAME "ROBOT 36"
#define ROBOT36_PASS_ADDR 0x2B820u
#define ROBOT36_PASS_BYTES 0x60u
#define ROBOT36_PASS_MAGIC 0x36525453u
enum { ROBOT36_PASS_STEPS = 32, ROBOT36_TICKS_PER_SECOND = 100 };

struct robot36_pass {
    uint32_t magic, issued_tick, rise_tick;
    uint32_t down10;
    uint16_t duration, interval;
    int16_t correction10[ROBOT36_PASS_STEPS + 1];
};

_Static_assert(sizeof(struct robot36_pass) <= ROBOT36_PASS_BYTES, "Robot 36 pass exceeds its mailbox");

#ifndef ROBOT36_PASS
#define ROBOT36_PASS ((volatile struct robot36_pass *)ROBOT36_PASS_ADDR)
#endif

/* An app launched from the ordinary menu gets the currently tuned channel.
 * Take the handoff only while the corresponding module request is fresh. */
static inline int robot36_pass_take(struct robot36_pass *out, uint32_t tick)
{
    volatile struct robot36_pass *shared = ROBOT36_PASS;
    if (shared->magic != ROBOT36_PASS_MAGIC) return 0;
    *out = *shared;
    shared->magic = 0;
    return tick - out->issued_tick <= 10u * ROBOT36_TICKS_PER_SECOND
        && out->down10 >= 1800000u && out->down10 <= 60000000u
        && out->duration && out->duration <= 0xFFFu
        && out->interval == (out->duration + ROBOT36_PASS_STEPS - 1u) / ROBOT36_PASS_STEPS;
}

static inline uint32_t robot36_pass_frequency(const struct robot36_pass *pass, uint32_t tick)
{
    int32_t elapsed = (int32_t)(tick - pass->rise_tick);
    if (elapsed < 0) elapsed = 0;
    unsigned duration = (unsigned)pass->duration * ROBOT36_TICKS_PER_SECOND;
    if ((unsigned)elapsed > duration) elapsed = (int32_t)duration;
    unsigned interval = (unsigned)pass->interval * ROBOT36_TICKS_PER_SECOND;
    unsigned index = (unsigned)elapsed / interval;
    int32_t correction = pass->correction10[index];
    if (index < ROBOT36_PASS_STEPS) {
        int32_t delta = pass->correction10[index + 1] - correction;
        correction += delta * (int32_t)((unsigned)elapsed % interval) / (int32_t)interval;
    }
    return (uint32_t)((int32_t)pass->down10 + correction);
}

#endif
