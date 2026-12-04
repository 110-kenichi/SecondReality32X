/*
 * Per-CPU time measurement with the SH7604 free-running timer.
 *
 * TCR = 1 selects phi/32. On an NTSC 32X the SH2 clock is
 * 53.693175 MHz * 3 / 7 = 23.011361 MHz, so one tick is 32 / 23.011361 MHz
 * = 1.39 us and the 16-bit counter wraps after 65536 ticks = 91.1 ms.
 * One 59.92 Hz VBlank period is about 12,000 ticks; the master measures it
 * (sh/vbl.h) instead of using that number.
 *
 * Longer times must be summed from differences shorter than 91 ms
 * (testpat_render sums one difference per line).
 */
#ifndef FRT_H
#define FRT_H

#include "hw.h"

static inline void frt_init(void)
{
    SH2_FRT_TCR = 0x01;   /* CKS = phi/32 */
}

/* Reading FRCH latches FRCL into a temporary register that FRCL then
 * returns. The master's VBlank interrupt also reads the FRT, so interrupts
 * are masked between the two reads (otherwise the handler would replace the
 * latched low byte). */
static inline u16 frt_read(void)
{
    u32 sr;
    __asm__ volatile ("stc sr,%0" : "=r"(sr) : : "memory");
    __asm__ volatile ("ldc %0,sr" : : "r"(sr | 0xF0) : "memory");
    u8 h = SH2_FRT_FRCH;
    u8 l = SH2_FRT_FRCL;
    __asm__ volatile ("ldc %0,sr" : : "r"(sr) : "memory");
    return (u16)((h << 8) | l);
}

#endif
