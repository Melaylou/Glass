/* SPDX-License-Identifier: MIT */
/* Drawing that reached a picture after Windows asked to show it, and the GPU speed at each finished
 * render. FAILURE-MODES-t6001-render.md 102 and 105. Registry value AgxwDrawRecord. */
#ifndef AGXW_DRAW_RECORD_H
#define AGXW_DRAW_RECORD_H

#include <stdint.h>

#define AGXW_DRAW_RECORD_MAGIC UINT32_C(0x31524441) /* 'ADR1' */
#define AGXW_DRAW_STEPS 8u                          /* steps 0 to 6; 7: not a step of the table */

struct agxw_draw_record
{
    uint32_t magic;
    uint32_t bytes;
    volatile uint32_t draws;       /* submissions that draw into a picture for the panel */
    volatile uint32_t draws_after; /* of these, into the picture Windows had asked for last */
    uint32_t renders[AGXW_DRAW_STEPS];
    uint32_t mhz[AGXW_DRAW_STEPS];
    uint64_t fragment_ticks[AGXW_DRAW_STEPS]; /* 24 MHz */
    uint32_t last_state; /* the firmware's word, in hundredths of a step */
    uint32_t max_power_mw;
};

static inline void agxw_draw_note_primary(struct agxw_draw_record *r, int asked_last)
{
    (void)__atomic_fetch_add(&r->draws, 1u, __ATOMIC_RELAXED);
    if (asked_last)
        (void)__atomic_fetch_add(&r->draws_after, 1u, __ATOMIC_RELAXED);
}

/* One caller at a time. */
static inline void agxw_draw_note_render(struct agxw_draw_record *r, uint32_t state, uint32_t mhz,
                                         uint32_t power_mw, uint64_t fragment_ticks)
{
    const uint32_t step = mhz != 0u && state / 100u < AGXW_DRAW_STEPS - 1u ? state / 100u
                                                                          : AGXW_DRAW_STEPS - 1u;

    r->renders[step]++;
    r->mhz[step] = mhz;
    r->fragment_ticks[step] += fragment_ticks;
    r->last_state = state;
    if (power_mw > r->max_power_mw)
        r->max_power_mw = power_mw;
}

#endif /* AGXW_DRAW_RECORD_H */
