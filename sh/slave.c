/*
 * Slave SH2: the PWM mixer (sh/mixer.c, runs in the DMA / CMD interrupts)
 * and the slave's share of drawing: render the slave's lines of each frame
 * the master publishes, then report the frame number and the render time
 * (shared.h); and the jobs a part hands it (sh/job.h).
 */
#include "hw.h"
#include "shared.h"
#include "frt.h"
#include "testpat.h"
#include "mixer.h"
#include "job.h"
#include "demo.h"
#include "visu.h"

#define SH2_CCR (*(volatile u8 *)0xFFFFFE92)   /* sh/start.s CacheControl */

#ifdef PWM_WATCH
/* User instruction 2026-12-09: watch the PWM FIFO's empty flag in the
 * slave's free time; count the times it went empty, the FRT counts since
 * the VBlank then (min / max; 1 frame = about 12000, phi / 32) and the
 * DMA's remaining transfers (min / max). */
static volatile u16 vbl_frt;
static u8 was_empty;

static void pwm_watch(void)
{
    volatile shared_block *sh = SHARED;
    int empty = (MARS_PWM_LEFT & 0x4000) != 0;
    if (empty && !was_empty) {
        u32 dt = (u16)(frt_read() - vbl_frt);
        u32 rem = SH2_DMA_TCR1;
        if (!sh->s_pw_n || dt < sh->s_pw_tmin) sh->s_pw_tmin = dt;
        if (!sh->s_pw_n || dt > sh->s_pw_tmax) sh->s_pw_tmax = dt;
        if (!sh->s_pw_n || rem < sh->s_pw_dmin) sh->s_pw_dmin = rem;
        if (!sh->s_pw_n || rem > sh->s_pw_dmax) sh->s_pw_dmax = rem;
        sh->s_pw_n++;
    }
    was_empty = (u8)empty;
}
#endif

void slave_vbl(void)                    /* sh/start.s slav_v_irq */
{
#ifdef PWM_WATCH
    vbl_frt = frt_read();
#endif
}

void s_main(void)
{
    volatile shared_block *sh = SHARED;
    u32 last = 0;

    frt_init();
    mixer_init();
    u32 last_job = 0;
#ifdef PWM_WATCH
    MARS_INTMASK_LO |= MARS_INT_V;          /* the slave's VBlank: vbl_frt */
#endif
    for (;;) {
#ifdef PWM_WATCH
        pwm_watch();
#endif
        u32 f, j = sh->m_job;
        if (j != last_job) {                /* a part's job (sh/job.h) */
            u32 kind = sh->m_job_kind, a = sh->m_job_a;
            const void *b = (const void *)sh->m_job_b;
            u32 m0 = mixer_ticks_sum;
            u16 t0 = frt_read();
            if (kind == JOB_PURGE)
                SH2_CCR = 0x11;             /* purge, cache on (start.s) */
            else if (kind == JOB_MNT_SCR || kind == JOB_MNT_REPLAY ||
                     kind == JOB_MNT_MARK)
                mntscrl_slave(kind, a, b, j);
            else if (kind == JOB_RAY_SCR || kind == JOB_RAY_REPLAY ||
                     kind == JOB_RAY_MARK)
                rayscrl_slave(kind, a, b, j);
            else if (kind == JOB_LENS)
                lens_slave(kind, a, b, j);
            else if (kind == JOB_PLZ)
                plz_slave(kind, a, b, j);
            else if (kind == JOB_COMAN)
                coman_slave(kind, a, b, j);
            else if (kind == JOB_JPLOGO)
                jplogo_slave(kind, a, b, j);
            else if (kind == JOB_TECHNO)
                techno_slave(kind, a, b, j);
            else if (kind == JOB_MINV)
                minvball_slave(kind, a, b, j);
            else if (kind == JOB_GLENZ)
                glenz_slave(kind, a, b, j);
            else if (kind == JOB_U2)
                visu_slave(kind, a, b, j);
            sh->s_job_ticks = (u16)(frt_read() - t0);
            sh->s_job_mix = mixer_ticks_sum - m0;  /* of it, the mixer */
            last_job = j;
            sh->s_job_done = j;
            continue;
        }
        /* jobs first: mix one piece between them (sh/mixer.c MIX_PIECE) */
        if (mixer_poll_piece())
            continue;
        if ((f = sh->m_frame) == last)
            continue;
        last = f;

        split_params p;
        p.mode = sh->p.mode;
        p.band = sh->p.band;
        p.il_m = sh->p.il_m;
        p.il_s = sh->p.il_s;
        p.work = sh->p.work;
        p.profile = sh->p.profile;
        p.phase = sh->p.phase;
        p.kind = sh->p.kind;

        sh->s_ticks = testpat_render(CPU_SLAVE, &p);   /* render only, not the wait */
        sh->s_frame = f;
    }
}
