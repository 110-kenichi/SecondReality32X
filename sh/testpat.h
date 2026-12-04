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
    TP_KINDS   = 5
};

int  line_owner(const split_params *p, int y);
/* returns the render time in FRT ticks (sum of per-line differences, so it
 * is correct past the 16-bit wrap of 91 ms) */
u32  testpat_render(int cpu, const split_params *p);

#endif
