/* sh/job.h: master side */
#include "job.h"
#include "shared.h"

static u32 seq;

void job_post(u32 kind, u32 a, const void *b)
{
    volatile shared_block *sh = SHARED;
    sh->m_job_kind = kind;
    sh->m_job_a = a;
    sh->m_job_b = (u32)b;
    sh->m_job = ++seq;                  /* last: the slave starts on this */
}

u32 job_next(void)
{
    return seq + 1;
}

void job_wait(void)
{
    volatile shared_block *sh = SHARED;
    while (sh->s_job_done != seq) ;
}

u32 job_slave_mix(void)
{
    return SHARED->s_job_mix;
}

u32 job_slave_ticks(void)
{
    return SHARED->s_job_ticks;
}
