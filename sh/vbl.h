/*
 * Master SH2 VBlank counter (sh/start.s main_v_irq).
 *
 * The master's own VBlank interrupt counts VBlanks and stores the FRT ticks
 * between the last two VBlanks. Both come from the same interrupt, so the
 * frame count and the VBlank length cannot disagree (the first version
 * divided master FRT time by the 68000's VBlank counter; the two were read
 * at slightly different moments around the buffer swap, so the time could
 * span one VBlank more or less than the count, e.g. 2 VBlanks / 1 = 24,000 or
 * 3 / 2 = 18,000 instead of about 12,000).
 * Only the master writes this (interrupt handler); master code reads it.
 */
#ifndef VBL_H
#define VBL_H

#include "hw.h"

typedef struct {
    u32 count;    /* VBlanks since the interrupt was enabled */
    u32 period;   /* FRT ticks between the last two VBlanks */
    u32 last;     /* FRC at the last VBlank */
    u32 total;    /* sum of period: FRT ticks to the last VBlank, 32 bits */
} vbl_state;

extern volatile vbl_state g_vbl;

/* master: FRT ticks as 32 bits (no 16-bit wrap after 91 ms): the ticks
 * to the last VBlank + the FRC since it; *vb: the VBlank count. With
 * interrupts masked, so the three and the FRC belong together (a VBlank
 * pending meanwhile: the FRC difference still counts from that last). */
static inline u32 vbl_ticks32(u32 *vb)
{
    u32 sr;
    __asm__ volatile ("stc sr,%0" : "=r"(sr) : : "memory");
    __asm__ volatile ("ldc %0,sr" : : "r"(sr | 0xF0) : "memory");
    u32 c = g_vbl.count, t = g_vbl.total, l = g_vbl.last;
    u8 h = SH2_FRT_FRCH;
    u8 lo = SH2_FRT_FRCL;
    __asm__ volatile ("ldc %0,sr" : : "r"(sr) : "memory");
    if (vb)
        *vb = c;
    return t + (u16)(((h << 8) | lo) - l);
}

/* MARS_INTMASK_LO / MARS_INT_V: sh/hw.h */

#endif
