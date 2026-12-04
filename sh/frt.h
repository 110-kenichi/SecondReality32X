/*
 * Per-CPU time measurement with the SH7604 free-running timer.
 *
 * TCR = 1 selects phi/32. On an NTSC 32X the SH2 clock is
 * 53.693175 MHz * 3 / 7 = 23.011361 MHz, so one tick is 32 / 23.011361 MHz
 * = 1.39 us and the 16-bit counter wraps after 65536 ticks = 91.1 ms
 * (more than 5 frames). One 59.92 Hz frame is about 12,000 ticks; the master
 * measures the real frame length instead of using that number.
 */
#ifndef FRT_H
#define FRT_H

#include "hw.h"

static inline void frt_init(void)
{
    SH2_FRT_TCR = 0x01;   /* CKS = phi/32 */
}

/* Reading FRCH latches FRCL, so read the high byte first. */
static inline u16 frt_read(void)
{
    u8 h = SH2_FRT_FRCH;
    u8 l = SH2_FRT_FRCL;
    return (u16)((h << 8) | l);
}

#endif
