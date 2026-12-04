/*
 * Data shared between the master and slave SH2.
 *
 * Rules (design doc "同期" / "キャッシュ", 32XDK wiki "Bugs and quirks"):
 *  - Always accessed through the cache-through alias (SHARED below); the two
 *    SH2 caches are not coherent.
 *  - Every field has exactly one writer. The two CPUs never write the same
 *    address, so the known lock-up on simultaneous writes cannot happen.
 *  - Master fields and slave fields sit in different 16-byte lines.
 */
#ifndef SHARED_H
#define SHARED_H

#include "hw.h"

/* how the 200 image lines are split between the CPUs */
enum { SPLIT_BAND = 0, SPLIT_INTERLEAVE = 1 };

typedef struct {
    u32 mode;      /* SPLIT_BAND / SPLIT_INTERLEAVE */
    u32 band;      /* SPLIT_BAND: lines 0..band-1 master, band..199 slave */
    u32 il_m;      /* SPLIT_INTERLEAVE: in each period of il_m + il_s lines */
    u32 il_s;      /*   the first il_m lines are master, the next il_s slave */
    u32 work;      /* test load: write passes per line (1..) */
    u32 profile;   /* test load shape: 0 flat, 1 bottom x4, 2 top x4 */
    u32 phase;     /* pattern animation */
    u32 kind;      /* how a line is written (testpat.h TP_*) */
} split_params;

typedef struct {
    /* written by the master only */
    split_params p;
    u32 m_frame;            /* frame number; written last, after p */
    u32 m_pad[16 - 9];
    /* written by the slave only */
    u32 s_frame;            /* = m_frame when the slave finished its lines */
    u32 s_ticks;            /* slave render time, FRT ticks */
    u32 s_pad[16 - 2];
} shared_block;

extern shared_block g_shared;
#define SHARED ((volatile shared_block *)CACHE_THROUGH(&g_shared))

#endif
