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

/* First part to run (make DEFS="-DSTART_PART=n"). Ported: ALKU (0), U2A (1), PAM (2), BEGLOGO, GLENZ (4), TUNNELI (5), TECHNO (6), PANIC (7), MNTSCRL (8), LNS&ZOOM (9), PLZPART (10), MINVBALL (11), RAYSCRL (12), 3DSINFLD (13), JPLOGO (14), ENDLOGO (16), ENDSCRL (17), U2E (18), CRED (19). */
#ifndef START_PART
#define START_PART PART_BEGLOGO
#endif

/* Music order to start from when the demo starts at a part: the C++
 * version's table, main.cpp:79-101 (order list index, 0xFE entries
 * counted). User decision 2026-12-05: "C++版の表にすべて揃えてよい".
 * Before, the A1200 port's table (src/m2/main.c start_pos), which started
 * MINVBALL at MUSIC1 order 64: it ended at the music mark before order 67
 * (DOTS/MAIN.C:190-194, FE at 67) in the fountain scene. The C++ value 77
 * comes right after the FE at 76.
 * BEGLOGO 14 (user decision 2026-12-05 "1で良い"): the original's BEGLOGO
 * starts when PAM ends (sync 10 after 13:00, DISINT.ASM:428-463, + 180
 * frames, OUTTAA.C:40-48, about 13:21) and ends after the fade of order 13
 * (rows 16..35 Dxx, C00 at 35), so MUSIC1 starts in the silence of order
 * 14 (empty pattern 31). From 13 the title cut MUSIC0 at full volume.
 * The 68000 carries speed / tempo from order 0 to this order (md/player.c
 * zcarrystate), as the original reaches the part with the song played.
 * PART_START_SONG_INIT: which module (0 = MUSIC0, 1 = MUSIC1). */
#define PART_START_ORDER_INIT { \
    0, 12, 13, 14,                      /* ALKU U2A PAM BEGLOGO      (MUSIC0) */ \
    0, 15, 20, 39, 42, 47, 62, 77, 88, 94, 98, /* GLENZ .. JPLOGO (MUSIC1) */ \
    70, 25, 43, 18, 28 }                /* DDSTARS ENDLOGO ENDSCRL U2E CRED */
#define PART_START_SONG_INIT { \
    0, 0, 0, 0, \
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, \
    0, 0, 0, 0, 0 }

/* Music restarts between parts in the normal run (U2.ASM restartmus,
 * ax = module, bx = order): before GLENZ MUSIC1 from order 0 (:815-818),
 * before U2E MUSIC0 from order 18 (:880-885). Not when the part is the
 * first one run (the 68000 starts the start table's music then). */
#define MUSIC_BEFORE_GLENZ  1, 0
#define MUSIC_BEFORE_U2E    0, 18

/* Master -> 68000 music request in COMM8 (demo builds only; the
 * measurement build, TESTPAT, uses COMM8 for the pad, 68000 -> master).
 * One writer per register: in the demo only the master writes COMM8.
 *   bits 15..12 request number (1..15, then 1 again; 0 = none yet)
 *   bit  8      module (0 MUSIC0, 1 MUSIC1)
 *   bits 7..0   order */
#define MUSREQ(seq, song, order) \
    ((unsigned short)((seq) << 12 | (song) << 8 | (order)))

#endif
