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
} vbl_state;

extern volatile vbl_state g_vbl;

/* MARS_INTMASK_LO / MARS_INT_V: sh/hw.h */

#endif
