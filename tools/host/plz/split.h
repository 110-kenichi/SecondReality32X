/*
 * Sharing a part's work between the two SH2s by units (MNTSCRL, RAYSCRL;
 * design doc, load sharing). The master posts a job (sh/job.h) and both
 * take units 0..n-1, the master from 0 up, the slave from n-1 down, one at
 * a time, until they meet.
 *
 * Claims are cache-through words tagged with the job number (bits 31..16,
 * the low 16 bits of job_post's number): the master takes unit w after
 * split_lo = w + 1 if then split_hi (of this job) > w; the slave takes unit
 * c after split_hi = c if then split_lo is of its job and <= c. So never
 * both (each reads the other's claim after writing its own). The master
 * does not wait for a slave that took nothing: when it took every unit,
 * any later claim of the slave fails. When the slave took units, the
 * master waits for split_from (of this job: the slave did units
 * split_from..n-1) and does the unit both backed off from. A job the slave
 * comes to late (a newer one is posted) does nothing: its tags no longer
 * match. (2026-12-05 hardware, MNTSCRL: a fixed half each waited for the
 * slave's mixer, 3400..3900 counts a buffer; 743ca46: the master waited
 * for a slave that had taken nothing.)
 *
 * The caches are not coherent: both CPUs purge their whole cache at the
 * start of each job (split_post / the slave's job entry), so a job reads,
 * cached, what the other CPU wrote in the jobs before it. Within a job no
 * data one CPU writes may be read by the other. (2026-12-05 hardware,
 * MNTSCRL: reading the shared tables cache-through cost 3.6 counts an
 * entry against 2.7 cached.)
 *
 * SPLIT_ONE_CPU (measurement build): the master does every unit.
 */
#ifndef SPLIT_H
#define SPLIT_H

#include "hw.h"
#include "job.h"
#include "mixer.h"

extern u32 split_lo, split_hi, split_from;  /* use through SPLIT_CT */
extern u32 split_tag;                       /* master: this job's tag */
#define SPLIT_CT(x) (*(volatile u32 *)CACHE_THROUGH(&(x)))
#define SPLIT_TAG(v) ((v) & 0xFFFF0000u)
#define SPLIT_NUM(v) ((v) & 0xFFFFu)

/* the slave's tag for job number seq */
#define SPLIT_SLAVE_TAG(seq) (((seq) & 0xFFFF) << 16)

/* slave, before it claims unit u: one piece of a queued sound buffer
 * (sh/mixer.c) while the master has more than SPLIT_MIX_LEFT units left
 * to meet it; the master takes more units meanwhile. (2026-12-05 hardware,
 * RAYSCRL with jobs first and mixing only between jobs: the DMA interrupt
 * had to mix 22 buffers in the part, each stopping the slave inside a
 * unit for a whole buffer; X 12679.) */
#define SPLIT_MIX_LEFT 4
#define SPLIT_MIX(tag, u) do {                                          \
    if (mixer_pending()) {                                              \
        u32 m_ = SPLIT_CT(split_lo);                                    \
        if (SPLIT_TAG(m_) == (tag) && (u) >= SPLIT_NUM(m_) + SPLIT_MIX_LEFT) \
            mixer_poll_piece();                                         \
    }                                                                   \
} while (0)

/* units 0..n-1; DO runs with u = the unit. Master (cpu 0, tag unused):
 * the value is the first unit it did not take (then SPLIT_REST). Slave
 * (tag = SPLIT_SLAVE_TAG of its job): FIN runs after its units, before it
 * reports split_from. */
#define SPLIT(cpu, tag, n, DO, FIN) ({                                  \
    u32 w_;                                                             \
    if ((cpu) == 0) {                                                   \
        for (w_ = 0; w_ < (n); w_++) {                                  \
            SPLIT_CT(split_lo) = split_tag | (w_ + 1);                  \
            u32 h_ = SPLIT_CT(split_hi);                                \
            if (SPLIT_TAG(h_) == split_tag && w_ >= SPLIT_NUM(h_))      \
                break;                                                  \
            { u32 u = w_; DO; }                                         \
        }                                                               \
    } else {                                                            \
        for (w_ = (n); w_ > 0; w_--) {                                  \
            u32 u = w_ - 1;                                             \
            SPLIT_MIX(tag, u);                                          \
            SPLIT_CT(split_hi) = (tag) | u;                             \
            u32 l_ = SPLIT_CT(split_lo);                                \
            if (SPLIT_TAG(l_) != (tag) || u < SPLIT_NUM(l_))            \
                break;                                                  \
            DO;                                                         \
        }                                                               \
        FIN;                                                            \
        SPLIT_CT(split_from) = (tag) | w_;                              \
    }                                                                   \
    w_; })

/* master, after its SPLIT returned w of n: the slave's units are done,
 * and a unit both backed off from is done here */
#define SPLIT_REST(w, n, DO) do {                                       \
    if ((w) < (n)) {                    /* the slave took units */      \
        u32 f_;                                                         \
        while (SPLIT_TAG(f_ = SPLIT_CT(split_from)) != split_tag)       \
            ;                                                           \
        for (u32 u = (w); u < SPLIT_NUM(f_); u++) { DO; }               \
    }                                                                   \
} while (0)

/* master: post a split job of n units, then purge its own cache */
void split_post(u32 kind, u32 a, const void *b, u32 n);

#endif
