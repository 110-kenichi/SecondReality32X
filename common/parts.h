/*
 * Parts of the demo, in the original's load order (shared by the 68000 and
 * the SH2s). docs/parts.md has the plan and the sources.
 *
 * Order: reference/SecondReality/MAIN/U2.ASM:60-90 (exe names) and
 * :789-907 (partexecute order):
 *   ALKU, U2A, PAM, BEGLOGO, (MUSIC1 from order 0) GLENZ, TUNNELI, TECHNO,
 *   PANICEND, MNTSCRL, LNS&ZOOM, PLZPART, MINVBALL, RAYSCRL, 3DSINFLD,
 *   JPLOGO, (MUSIC0 order 18) U2E, (order 25) ENDLOGO, CRED, ENDSCRL;
 *   the hidden DDSTARS runs with MUSIC0 from order 70.
 */
#ifndef PARTS_H
#define PARTS_H

/* Numbers as the A1200 port's scene list (src/m2/parts/scenes.c 0..19), so
 * its notes and start table can be used as they are. */
enum {
    PART_ALKU, PART_U2A, PART_PAM, PART_BEGLOGO,
    PART_GLENZ, PART_TUNNELI, PART_TECHNO, PART_PANIC, PART_MNTSCRL,
    PART_LNSZOOM, PART_PLZPART, PART_MINVBALL, PART_RAYSCRL, PART_3DSINFLD,
    PART_JPLOGO, PART_DDSTARS, PART_ENDLOGO, PART_ENDSCRL, PART_U2E,
    PART_CRED,
    PART_COUNT
};

/* Order in which the parts run (U2.ASM:789-911, normal run; the hidden
 * DDSTARS, :893-901, only when chosen, so it is not in the list). */
#define PART_RUN_ORDER_INIT { \
    PART_ALKU, PART_U2A, PART_PAM, PART_BEGLOGO, PART_GLENZ, PART_TUNNELI, \
    PART_TECHNO, PART_PANIC, PART_MNTSCRL, PART_LNSZOOM, PART_PLZPART, \
    PART_MINVBALL, PART_RAYSCRL, PART_3DSINFLD, PART_JPLOGO, PART_U2E, \
    PART_ENDLOGO, PART_CRED, PART_ENDSCRL }

/* First part to run (make DEFS="-DSTART_PART=n"). Ported: BEGLOGO, ENDLOGO (16), ENDSCRL (17). */
#ifndef START_PART
#define START_PART PART_BEGLOGO
#endif

/* Music order to start from when the demo starts at a part: the A1200
 * port's table (SecondReality-A1200 src/m2/main.c start_pos, its notes:
 * MUSIC1 from order 0 after BEGLOGO, U2.ASM:817-821; U2E 18, hidden 70,
 * ENDLOGO 25, U2.ASM:866-907; the others a little before the part).
 * Only MUSIC0 (section 0) is in the ROM so far. */
#define PART_START_ORDER_INIT { \
    0, 11, 13, 13,                      /* ALKU U2A PAM BEGLOGO      (MUSIC0) */ \
    0, 12, 16, 16, 33, 39, 52, 64, 74, 78, 82, /* GLENZ .. JPLOGO (MUSIC1) */ \
    70, 25, 43, 18, 25 }                /* DDSTARS ENDLOGO ENDSCRL U2E CRED */

#endif
