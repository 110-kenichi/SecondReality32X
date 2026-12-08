/*
 * Work the master hands to the slave SH2 during a part (design doc, load
 * sharing: MNTSCRL / RAYSCRL split their pixels, 2026-12-05). One job at a
 * time: job_post() publishes it in the shared block (cache-through), the
 * slave runs it (sh/slave.c) and reports its number back; job_wait()
 * waits for that. The slave's PWM mixer keeps running in its interrupts.
 */
#ifndef JOB_H
#define JOB_H

#include "hw.h"

enum {
    JOB_PURGE = 1,          /* purge the slave's cache (new tables in SDRAM) */
    JOB_MNT_SCR,            /* MNTSCRL: the slave's half of one scr */
    JOB_MNT_REPLAY,         /* MNTSCRL: the slave's share of the replay */
    JOB_MNT_MARK,           /* MNTSCRL: the slave's share of the marking */
    JOB_RAY_SCR,            /* RAYSCRL: the slave's chunks of one scr */
    JOB_RAY_REPLAY,         /* RAYSCRL: the slave's share of the replay */
    JOB_RAY_MARK,           /* RAYSCRL: the slave's share of the marking */
    JOB_LENS,               /* LNS&ZOOM: the slave's units (wipe, lens, rotate) */
    JOB_PLZ,                /* PLZPART: the slave's plasma columns */
    JOB_COMAN,              /* 3DSINFLD: the slave's landscape columns */
    JOB_JPLOGO,             /* JPLOGO: the slave's lines */
    JOB_TECHNO,             /* TECHNO: the slave's rows (a: 1 circles, 2 bars) */
    JOB_MINV,               /* MINVBALL: the slave's dots */
    JOB_GLENZ,              /* GLENZ: the slave's rows (pass2, pass3, copy) */
    JOB_U2                  /* U2A / U2E: the slave's fill units (sh/visu.c) */
};

void job_post(u32 kind, u32 a, const void *b);
void job_wait(void);
u32  job_next(void);            /* the number the next job_post gets */
u32  job_slave_ticks(void);     /* FRT counts the slave's last job took */
u32  job_slave_mix(void);       /* ... of them, in the mixer interrupt */

#endif
