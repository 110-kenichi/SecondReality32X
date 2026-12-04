/*
 * Slave SH2: the PWM mixer (sh/mixer.c, runs in the DMA / CMD interrupts)
 * and the slave's share of drawing: render the slave's lines of each frame
 * the master publishes, then report the frame number and the render time
 * (shared.h).
 */
#include "hw.h"
#include "shared.h"
#include "frt.h"
#include "testpat.h"
#include "mixer.h"

void s_main(void)
{
    volatile shared_block *sh = SHARED;
    u32 last = 0;

    frt_init();
    mixer_init();
    for (;;) {
        u32 f;
        while ((f = sh->m_frame) == last) ;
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
