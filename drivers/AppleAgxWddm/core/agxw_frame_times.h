/* SPDX-License-Identifier: MIT */
/* When Windows asked for each frame, when it went to the panel and when the panel showed it.
 * FAILURE-MODES-t6001-render.md 95 to 99. Host memory only, no lock: asked and sent write one
 * table entry each, shown (one caller at a time) writes the record. A reader may find the newest
 * entry half written. Times are of one steady counter with `frequency` ticks per second. */
#ifndef AGXW_FRAME_TIMES_H
#define AGXW_FRAME_TIMES_H

#include <stdint.h>

#define AGXW_FRAME_TIMES_MAGIC UINT32_C(0x31544641) /* 'AFT1' */
#define AGXW_FRAME_OPEN 64u
#define AGXW_FRAME_BUCKETS 128u /* 10 s each; the last one takes everything later */
#define AGXW_FRAME_RING 256u
#define AGXW_FRAME_PAUSE_US 250000u

/* What took longest above its normal length: 0 until Windows asked, 1 until sent (the driver, and
 * the GPU finishing the picture), 2 at the panel, whose normal length is up to one period. */
struct agxw_frame_time
{
    uint32_t shown_us; /* since the first frame */
    uint32_t asked_us; /* from the frame before being shown to Windows asking; 0 if asked earlier */
    uint32_t sent_us;  /* from asking to sending */
    uint32_t panel_us; /* from sending to shown */
};
struct agxw_frame_bucket
{
    uint16_t gaps[4];  /* 1, 2, 3, 4 or more refresh periods after the frame before */
    uint16_t cause[3]; /* of the gaps of 2 and more */
    uint16_t pauses;   /* over AGXW_FRAME_PAUSE_US */
    uint32_t longest_us;
};
struct agxw_frame_times
{
    uint32_t magic;
    uint32_t bytes;
    uint32_t period_us; /* newest */
    uint32_t asked;
    uint32_t sent;
    uint32_t shown;
    uint32_t unmatched; /* shown, but not asked for by Windows as a new frame */
    uint32_t late;      /* entries written to late_frames */
    uint64_t frequency;
    uint64_t first;          /* counter at the first frame shown */
    uint64_t first_walltime; /* Windows time (100 ns since 1601) of the same moment */
    struct agxw_frame_bucket buckets[AGXW_FRAME_BUCKETS];
    struct agxw_frame_time late_frames[AGXW_FRAME_RING]; /* rings: entry n at n % RING */
    struct agxw_frame_time frames[AGXW_FRAME_RING];
};
struct agxw_frame_open
{
    volatile uint64_t number; /* 0 while being written */
    volatile uint64_t asked;
    volatile uint64_t sent;
};
struct agxw_frame_recorder
{
    struct agxw_frame_open open[AGXW_FRAME_OPEN];
    uint64_t last_shown;
    struct agxw_frame_times times;
};

static inline void agxw_frame_asked(struct agxw_frame_recorder *r, uint64_t number, uint64_t now)
{
    struct agxw_frame_open *o = &r->open[number % AGXW_FRAME_OPEN];

    __atomic_store_n(&o->number, 0u, __ATOMIC_SEQ_CST);
    o->asked = now;
    o->sent = 0u;
    __atomic_store_n(&o->number, number, __ATOMIC_SEQ_CST);
    (void)__atomic_fetch_add(&r->times.asked, 1u, __ATOMIC_RELAXED);
}

static inline void agxw_frame_sent(struct agxw_frame_recorder *r, uint64_t number, uint64_t now)
{
    struct agxw_frame_open *o = &r->open[number % AGXW_FRAME_OPEN];

    if (number != 0u && __atomic_load_n(&o->number, __ATOMIC_SEQ_CST) == number)
        o->sent = now;
    (void)__atomic_fetch_add(&r->times.sent, 1u, __ATOMIC_RELAXED);
}

static inline uint32_t agxw_frame_us(const struct agxw_frame_recorder *r, uint64_t from, uint64_t to)
{
    const uint64_t f = r->times.frequency;
    uint64_t t, us;

    if (f == 0u || to <= from)
        return 0u;
    t = to - from;
    us = (t / f) * 1000000u + (t % f) * 1000000u / f;
    return us > UINT32_MAX ? UINT32_MAX : (uint32_t)us;
}

static inline void agxw_frame_count(uint16_t *n)
{
    if (*n != UINT16_MAX)
        (*n)++;
}

static inline void agxw_frame_shown(struct agxw_frame_recorder *r, uint64_t number, uint64_t now,
                                    uint64_t frequency, uint32_t period_us, uint64_t walltime)
{
    const struct agxw_frame_open *o = &r->open[number % AGXW_FRAME_OPEN];
    struct agxw_frame_times *t = &r->times;
    const uint64_t before = r->last_shown;
    struct agxw_frame_time f;
    struct agxw_frame_bucket *b;
    uint64_t asked = 0u, sent = 0u;
    uint32_t gap, periods, over[3], cause, i;

    if (t->magic == 0u)
    {
        t->bytes = (uint32_t)sizeof(*t);
        t->frequency = frequency;
        t->first = now;
        t->first_walltime = walltime;
        t->magic = AGXW_FRAME_TIMES_MAGIC;
    }
    if (number != 0u && __atomic_load_n(&o->number, __ATOMIC_SEQ_CST) == number)
    {
        asked = o->asked;
        sent = o->sent;
        if (__atomic_load_n(&o->number, __ATOMIC_SEQ_CST) != number)
            asked = 0u;
    }
    t->period_us = period_us;
    r->last_shown = now;
    if (asked == 0u || sent == 0u)
    {
        t->unmatched++;
        return;
    }
    f.shown_us = agxw_frame_us(r, t->first, now);
    f.asked_us = before != 0u ? agxw_frame_us(r, before, asked) : 0u;
    f.sent_us = agxw_frame_us(r, asked, sent);
    f.panel_us = agxw_frame_us(r, sent, now);
    t->frames[t->shown % AGXW_FRAME_RING] = f;
    t->shown++;
    if (before == 0u || period_us == 0u)
        return;
    i = f.shown_us / 10000000u;
    b = &t->buckets[i < AGXW_FRAME_BUCKETS ? i : AGXW_FRAME_BUCKETS - 1u];
    gap = agxw_frame_us(r, before, now);
    if (gap > AGXW_FRAME_PAUSE_US)
    {
        agxw_frame_count(&b->pauses);
        return;
    }
    if (gap > b->longest_us)
        b->longest_us = gap;
    periods = (gap + period_us / 2u) / period_us;
    if (periods < 2u)
    {
        agxw_frame_count(&b->gaps[0]);
        return;
    }
    agxw_frame_count(&b->gaps[periods > 4u ? 3u : periods - 1u]);
    over[0] = f.asked_us;
    /* Not the time the frame before was still on its way: only one is sent at a time. */
    over[1] = agxw_frame_us(r, asked > before ? asked : before, sent);
    over[2] = f.panel_us > period_us ? f.panel_us - period_us : 0u;
    cause = over[1] > over[0] ? 1u : 0u;
    if (over[2] > over[cause])
        cause = 2u;
    agxw_frame_count(&b->cause[cause]);
    t->late_frames[t->late % AGXW_FRAME_RING] = f;
    t->late++;
}

#endif /* AGXW_FRAME_TIMES_H */
