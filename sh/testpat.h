/*
 * Stage-1 test pattern: each CPU fills only the image lines it owns, in its
 * own colour range, so the split is visible on screen:
 *   master: palette 16..47 (red), slave: palette 48..79 (blue).
 * The load per line is "work" write passes (x4 on half the screen with
 * profile 1/2), to compare the split modes under an uneven load.
 */
#ifndef TESTPAT_H
#define TESTPAT_H

#include "shared.h"

enum { CPU_MASTER = 0, CPU_SLAVE = 1 };

#define PAL_MASTER  16
#define PAL_SLAVE   48

/* line write kinds (split_params.kind), START cycles them */
enum {
    TP_PATTERN = 0,   /* colour computed per pixel, 32-bit writes */
    TP_FILL32  = 1,   /* one colour per line, one 32-bit write per loop */
    TP_FILL32U = 2,   /* one colour per line, 8 x 32-bit writes per loop */
    TP_FILL8   = 3,   /* one colour per line, 8-bit writes */
    TP_FILL16  = 4,   /* one colour per line, 16-bit writes */
    /* whole screen by the master alone (the slave draws nothing):
     * is the frame buffer bandwidth shared by the two CPUs or per CPU? */
    TP_SOLO32  = 5,   /* = K1 loop, all 200 lines */
    TP_SOLO32U = 6,   /* = K2 loop, all 200 lines */
    TP_VDPFILL = 7,   /* 32X VDP auto fill, 125 fills of 256 words */
    TP_DMACOPY = 8,   /* SH2 DMAC ch0: SDRAM image -> frame buffer */
    TP_DMAFILL = 9,   /* SH2 DMAC ch0: one long in SDRAM -> frame buffer */
    /* colour computed per pixel (line split as usual): where to build a line */
    TP_PIX8    = 10,  /* straight into the frame buffer, 8-bit writes */
    TP_PIXSD   = 11,  /* in SDRAM (cached), then 32-bit copy */
    TP_PIXOC   = 12,  /* in on-chip RAM (cache in 2-way + 2 KB RAM mode),
                         then 32-bit copy */
    TP_SLAVE32 = 13,  /* = K5 but by the slave alone (the master draws nothing) */
    TP_KINDS   = 14
};

/* K8 / K9: CPU work done while the DMA runs (master only, FRT ticks):
 * work_dma = time of a fixed register-only loop started right after the DMA,
 * work_base = the same loop with no DMA running */
void testpat_dma_work(u32 *work_dma, u32 *work_base);

int  line_owner(const split_params *p, int y);
/* returns the render time in FRT ticks (sum of per-line differences, so it
 * is correct past the 16-bit wrap of 91 ms) */
u32  testpat_render(int cpu, const split_params *p);

#endif
