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

#define BENCH_STEPS 4           /* sh/mixer.c rom_bench */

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
    u32 m_job;              /* sh/job.c: job number; written last */
    u32 m_job_kind, m_job_a, m_job_b;
    u32 m_pad[16 - 13];
    /* written by the slave only */
    u32 s_frame;            /* = m_frame when the slave finished its lines */
    u32 s_ticks;            /* slave render time, FRT ticks (includes the
                               mixer interrupts that landed in it) */
    /* sound (sh/mixer.c, slave DMA / CMD interrupts) */
    u32 s_mix_ticks;        /* FRT ticks the last buffer's mix took */
    u32 s_mix_max;          /* largest s_mix_ticks so far */
    u32 s_mix_buffers;      /* buffers mixed */
    u32 s_max_buffer;       /* s_mix_buffers when s_mix_max was set */
    u32 s_max_pos;          /* music position (ord << 16 | row << 8) mixed then */
    u32 s_max_cmds;         /* CMD packets taken during that mix */
    u32 s_max_voices;       /* voices mixed in that buffer (any part of it) */
    u32 s_bench_cached[BENCH_STEPS];  /* sh/mixer.c rom_bench: one buffer, */
    u32 s_bench_through[BENCH_STEPS]; /* cached / cache-through ROM reads */
    u32 s_ct_step;          /* step from which the mixer reads cache-through */
    u32 s_underruns;        /* tick records missing when the mixer needed one */
    u32 s_ord_row;          /* as heard: np_ord << 16 | np_row << 8 | np_zplus */
    u32 s_zinfo;            /* as heard: np_zinfo << 8 | playing */
    u32 s_tick_count;       /* tick records played (np_zframe-like) */
    u32 s_job_done;         /* = m_job when the slave finished that job */
    u32 s_job_ticks;        /* FRT counts that job took */
    u32 s_job_mix;          /* FRT counts the mixer interrupt took in it */
    u32 s_mix_late;         /* buffers the DMA interrupt had to mix */
    u32 s_mix2_bad;         /* sh/mixer.c: mix2_asm differed from the C at
                               start-up (then the C is used) */
    /* SND_DIAG (sh/mixer.c): */
    u32 s_stale;            /* buffers the DMA began before they were mixed */
    u32 s_fifo_empty;       /* DMA interrupts that found the left PWM FIFO
                               empty (the output held a sample) */
    u32 s_ev_pos;           /* s_ord_row of the last stale / empty event */
    u32 s_pw_n, s_pw_l, s_pw_w, s_pw_tmin, s_pw_tmax, s_pw_dmin, s_pw_dmax;  /* PWM_WATCH */
    u32 s_ct_bad;
    u32 s_full_restart;     /* SND_DIAG: DMA restarts with the FIFO full */           /* sample bytes that read differently through the
                               cached and the cache-through ROM alias */
    u32 s_pad[16 - 14];
} shared_block;

extern shared_block g_shared;
#define SHARED ((volatile shared_block *)CACHE_THROUGH(&g_shared))

#endif
