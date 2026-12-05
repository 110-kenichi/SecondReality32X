/* sh/split.h */
#include "split.h"

u32 split_lo, split_hi, split_from;
u32 split_tag;

void split_post(u32 kind, u32 a, const void *b, u32 n)
{
    split_tag = (job_next() & 0xFFFF) << 16;
    SPLIT_CT(split_lo) = split_tag;
    SPLIT_CT(split_hi) = split_tag | n;
#ifndef SPLIT_ONE_CPU       /* measurement build: the master does every unit */
    job_post(kind, a, b);
#else
    (void)kind; (void)a; (void)b;
#endif
    cache_purge();          /* what the slave wrote in the jobs before */
}
