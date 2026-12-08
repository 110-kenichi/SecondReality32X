/*
 * MINVBALL: 512 bouncing balls ("MiniVectorBalls").
 * Original: reference/SecondReality/DOTS/MAIN.C and ASM.ASM (MINVBALL.EXE,
 * MAIN/U2.ASM:92 exe15). C++ version: Parts/DOTS/DOTS_MAIN.cpp ("C++:").
 * 320x200 as the original (mode 13h, MAIN.C:125).
 *
 * MAIN.C, step by step:
 *   :91-124  512 dots, a shuffled order (dottaul), all at x=0 z=0,
 *            y = 2560 - 22000; grav 3, gravd 13, bottom 8105
 *   :127-147 palette: 64 ball colours a*4+b (a = depth 0..15, b = shade
 *            0..3), 255 = (31,0,15), 64..163 the floor ramp
 *   :148-151 pal = that palette; the DAC black
 *   :152-155 floor: line 100+a in colour 64+a; the top half colour 0
 *   :156-167 depth tables (ball colours per depth)
 *   :171-183 fade in: b = 64..0: pal2 = max(pal - b, 0), 2 waitb, set
 *   :185-284 until frame 2450 or the music mark (dis_musplus() in -3..-1):
 *            repeat = waitb; if frame > 2300 set pal2; repeat x step;
 *            drawdots
 * drawdots (ASM.ASM:51-217) projects every dot, draws its shadow (2 pixels
 * colour 87) and, after its gravity step, the ball (4 x 3 pixels from the
 * depth tables). A dot off the screen sideways or with its shadow off the
 * screen skips its gravity step (ASM.ASM:95-105 jump to @@2).
 *
 * Timing: on the original's fast PCs repeat is 1: one step and one
 * drawdots per 70 Hz frame, so the gravity (in drawdots) also runs per
 * 70 Hz frame. Here every 70 Hz step runs the step and drawdots' maths
 * (projection + gravity); the screen shows the last one each VBlank.
 *
 * Screen: the original restores each ball's old place from a copy of the
 * background (bgpic) on its single page. Here the back buffer is redrawn
 * each frame: VDP fills (the background is one colour per line), then the
 * dots in the original order. Same picture, except the original's erase of
 * a later dot's old place could cut into an earlier dot drawn this frame.
 *
 * rand(): the original is built with Microsoft C (MAKEFILE: cl), whose
 * rand() is holdrand = holdrand * 214013 + 2531011, (holdrand >> 16) &
 * 0x7FFF, holdrand starting at 1. The C++ version uses another generator
 * (C++:48-56, seed 10); the dots are random either way.
 * int is 16 bits in the original (MS C large model): values are kept as
 * s16 where the original stores words.
 */
#include "demo.h"
#include "video.h"
#include "work.h"
#include "split.h"
#ifdef PART_PROF
#include "frt.h"
#include "text.h"
#endif

#define DATA_DOTSIN  6          /* tools/make_data.py: DOTS/SIN1024.INC, s16 */
#define NDOTS        512        /* MAIN.C:91 */

typedef struct { s16 x, y, z, yadd; s16 sx, shy, by; u8 dep; } dot_t;

static const s16 *sin1024;
/* the dots in part_work (8 KB): .bss reached the master stack at
 * 0x0603F000 (sh/sh.ld) */
#define dot ((dot_t *)part_work)
static u16 dottaul[NDOTS];
static u8 pal[768], pal2[768];
static u8 depth1[128], depth2a[128], depth2b[128];  /* colours per depth */
static u32 holdrand;
static int frame, f, i, j, dropper, grav, gravd, rot, rots, rota;
static s16 gravity, gravityd, gravitybottom, rotsin, rotcos;
static int phase, fade_w, armed, flip_pending;

static int ms_rand(void)
{
    holdrand = holdrand * 214013u + 2531011u;
    return (int)((holdrand >> 16) & 0x7FFF);
}

static int isin(int deg) { return sin1024[deg & 1023]; }
static int icos(int deg) { return sin1024[(deg + 256) & 1023]; }

static const int cols[12] = { 0,0,0, 4,25,30, 8,40,45, 16,55,60 };  /* MAIN.C:72-76 */

static void make_palette(void)          /* MAIN.C:127-147 */
{
    for (int k = 0; k < 768; k++)
        pal[k] = 0;                     /* the rest is not drawn with */
    for (int a = 0; a < 16; a++)
        for (int b = 0; b < 4; b++) {
            int c = 100 + a * 9;
            u8 *p = &pal[(a * 4 + b) * 3];
            p[0] = (u8)cols[b * 3 + 0];
            p[1] = (u8)(cols[b * 3 + 1] * c / 256);
            p[2] = (u8)(cols[b * 3 + 2] * c / 256);
        }
    pal[255 * 3 + 0] = 31; pal[255 * 3 + 1] = 0; pal[255 * 3 + 2] = 15;
    for (int a = 0; a < 100; a++) {
        int c = 64 - 256 / (a + 4);
        c = c * c / 64;
        u8 *p = &pal[(64 + a) * 3];
        p[0] = p[1] = p[2] = (u8)(c / 4);
    }
}

static void make_depth(void)            /* MAIN.C:156-167 */
{
    for (int a = 0; a < 128; a++) {
        int c = a - (43 + 20) / 2;
        c = c * 3 / 4;
        c += 8;
        if (c < 0) c = 0; else if (c > 15) c = 15;
        c = 15 - c;
        /* depthtable1/3 = 0x202 + 0x04040404 c: pixels x+1, x+2 = 2 + 4c;
         * depthtable2 = 0x02030302 + 0x04040404 c: x..x+3 = 2,3,3,2 + 4c */
        depth1[a] = (u8)(2 + 4 * c);
        depth2a[a] = (u8)(2 + 4 * c);
        depth2b[a] = (u8)(3 + 4 * c);
    }
}

/* Background (MAIN.C:152-155) by VDP fills: lines 0..99 colour 0, line
 * 100 + a colour 64 + a. A fill is at most 256 words and must not cross a
 * 256-word boundary: on hardware the fill address counts in its low 8 bits
 * only and wraps inside the 256-word block (2026-12-05 hardware report:
 * the floor lines, 160 words from 0x100 + 160 * line, left old dots in the
 * lower right; ares fills on across the boundary, so it did not show). */
static void vdp_fill(u32 word_adr, u32 words, u8 c)
{
    while (words) {
        u32 n = 256 - (word_adr & 255);   /* up to the block's end */
        if (n > words) n = words;
        while (MARS_VDP_FBCTL & MARS_VDP_FEN) ;
        MARS_VDP_FILLEN = (u16)(n - 1);
        MARS_VDP_FILADR = (u16)word_adr;
        MARS_VDP_FILDAT = (u16)(c << 8 | c);
        word_adr += n;
        words -= n;
    }
}

static void draw_background(void)
{
    vdp_fill(IMG_BYTE >> 1, 100 * IMG_W / 2, 0);
    for (int a = 0; a < 100; a++)
        vdp_fill((IMG_BYTE + (100 + a) * IMG_W) >> 1, IMG_W / 2, (u8)(64 + a));
    while (MARS_VDP_FBCTL & MARS_VDP_FEN) ;
}

/* drawdots' maths (ASM.ASM:63-178) for one dot: screen places into
 * sx / shy / by (-1 = not drawn) and the gravity step. Each dot on its
 * own: the two SH2s share them (below). */
static RAMCODE void dot_one(dot_t *d)
{
    d->sx = d->shy = d->by = -1;
    /* depth: high words of z*cos and x*sin (ASM.ASM:63-72) */
    s16 bp = (s16)((s16)(((s32)d->z * rotcos) >> 16) -
                   (s16)(((s32)d->x * rotsin) >> 16) + 9000);
    if (bp == 0)
        return;                         /* the original would fault */
    s32 v = (s32)d->x * rotcos + (s32)d->z * rotsin;   /* :74-81 */
    v >>= 8;                                          /* :82-83 */
    v += v >> 3;                                      /* :85-90 */
    s16 sx = (s16)(hw_div(v, bp) + 160);                     /* :92-93 */
    if ((u16)sx > 319)
        return;                         /* @@2: no shadow, no ball, no gravity */
    s16 shy = (s16)(hw_div(0x80000L, bp) + 100);             /* :100-103 */
    if ((u16)shy > 199)
        return;                         /* @@2 */
    d->sx = sx;
    d->shy = shy;
    /* gravity (:122-136) */
    d->yadd = (s16)(d->yadd + gravity);
    s16 ny = (s16)(d->y + d->yadd);
    if (ny >= gravitybottom) {
        s16 m = (s16)(-d->yadd * gravityd);           /* imul, low word */
        d->yadd = (s16)(m >> 4);
        ny = (s16)(ny + d->yadd);
    }
    d->y = ny;
    s16 by = (s16)(hw_div((s32)d->y << 6, bp) + 100);      /* :137-141 */
    if ((u16)by > 199)
        return;                         /* @@3: no ball */
    d->by = by;
    /* depth colour: (bp >> 6) & ~3 is a byte offset into a dword
     * table (:162-163, :172): entry bp >> 8 */
    d->dep = (u8)(((u16)bp >> 8) & 127);
}

/* the dots by units of DOT_U over both SH2s (sh/split.h; user decision
 * 2026-12-08 "ボールの計算を 2 つの SH2 で分ける": on hardware 2 steps took
 * M 9000, 3 steps 14000 FRT, so frames with 2 steps went over a VBlank).
 * A dot is one 16-byte cache line (part_work is 16-byte aligned), so the
 * two CPUs never write the same line. */
#define DOT_U      32
#define DOT_UNITS  (NDOTS / DOT_U)

static RAMCODE void dot_unit(u32 u)
{
    dot_t *d = &dot[u * DOT_U];
    for (int k = 0; k < DOT_U; k++)
        dot_one(d + k);
}

RAMCODE void minvball_slave(u32 kind, u32 a, const void *b, u32 seq)
{
    (void)kind; (void)a; (void)b;
    u32 tag = SPLIT_SLAVE_TAG(seq);
    cache_purge();              /* the dots and the step's values as the master wrote them */
    SPLIT(1, tag, DOT_UNITS, dot_unit(u), );
}

static void dots_step(void)
{
    split_post(JOB_MINV, 0, 0, DOT_UNITS);
    u32 w = SPLIT(0, 0, DOT_UNITS, dot_unit(u), );
    SPLIT_REST(w, DOT_UNITS, dot_unit(u));
    cache_purge();              /* the slave's dots for main_step and draw_dots */
}

/* one pass of MAIN.C:196-282 (while (repeat--) { ... }) */
static void main_step(void)
{
    int a, b, c;
    frame++;
    if (frame == 500) f = 0;
    i = dottaul[j];
    j++; j %= NDOTS;
    dot_t *d = &dot[i];
    if (frame < 500) {
        d->x = (s16)(isin(f * 11) * 40);
        d->y = (s16)(icos(f * 13) * 10 - dropper);
        d->z = (s16)(isin(f * 17) * 40);
        d->yadd = 0;
    } else if (frame < 900) {
        d->x = (s16)(icos(f * 15) * 55);
        d->y = (s16)dropper;
        d->z = (s16)(isin(f * 15) * 55);
        d->yadd = -260;
    } else if (frame < 1700) {
        a = sin1024[frame & 1023] / 8;
        d->x = (s16)(icos(f * 66) * a);
        d->y = 8000;
        d->z = (s16)(isin(f * 66) * a);
        d->yadd = -300;
    } else if (frame < 2360) {
        d->x = (s16)(ms_rand() - 16384);
        d->y = (s16)(8000 - ms_rand() / 2);
        d->z = (s16)(ms_rand() - 16384);
        d->yadd = 0;
        if (frame > 1900 && !(frame & 31) && grav > 0) grav--;
    } else if (frame < 2400) {
        a = frame - 2360;
        for (b = 0; b < 768; b += 3) {
            c = pal[b + 0] + a * 3; if (c > 63) c = 63; pal2[b + 0] = (u8)c;
            c = pal[b + 1] + a * 3; if (c > 63) c = 63; pal2[b + 1] = (u8)c;
            c = pal[b + 2] + a * 4; if (c > 63) c = 63; pal2[b + 2] = (u8)c;
        }
    } else if (frame < 2440) {
        a = frame - 2400;
        for (b = 0; b < 768; b += 3) {
            c = 63 - a * 2; if (c < 0) c = 0;
            pal2[b + 0] = pal2[b + 1] = pal2[b + 2] = (u8)c;
        }
    }
    if (dropper > 4000) dropper -= 100;
    rotcos = (s16)(icos(rot) * 64); rotsin = (s16)(isin(rot) * 64);
    rots += 2;
    if (frame > 1900) {
        rot += rota / 64;               /* C division: toward zero */
        rota--;
    } else rot = isin(rots);
    f++;
    gravity = (s16)grav;
    gravityd = (s16)gravd;
}

/* draw the dots of the last dots_step into the back buffer, in the
 * original order: shadow (ASM.ASM:113-117), then ball (:172-177). The
 * frame buffer is linear like VGA memory, so x + 3 past 319 goes on to
 * the next line as in the original. */
static void draw_dots(void)
{
    volatile u8 *fb = IMG_LINE(0);
    for (int k = 0; k < NDOTS; k++) {
        const dot_t *d = &dot[k];
        if (d->shy < 0)
            continue;
        u32 o = (u32)d->shy * IMG_W + (u32)d->sx;
        fb[o] = 87;
        if (o + 1 < IMG_W * IMG_H) fb[o + 1] = 87;
        if (d->by < 0)
            continue;
        o = (u32)d->by * IMG_W + (u32)d->sx;
        u8 c1 = depth1[d->dep], c2a = depth2a[d->dep], c2b = depth2b[d->dep];
        static const s16 off[8] = { 1, 2, 320, 321, 322, 323, 641, 642 };
        u8 val[8] = { c1, c1, c2a, c2b, c2b, c2a, c1, c1 };
        for (int n = 0; n < 8; n++) {
            u32 q = o + (u32)off[n];
            if (q < IMG_W * IMG_H)
                fb[q] = val[n];
        }
    }
}

void minvball_init(void)
{
    sin1024 = (const s16 *)demo_data(DATA_DOTSIN, 0);
    holdrand = 1;                       /* MS C: rand() before any srand() */
    int a, b, c, d;
    for (a = 0; a < NDOTS; a++) dottaul[a] = (u16)a;     /* :92-100 */
    for (a = 0; a < 500; a++) {
        b = ms_rand() % NDOTS; c = ms_rand() % NDOTS;
        d = dottaul[b]; dottaul[b] = dottaul[c]; dottaul[c] = (u16)d;
    }
    dropper = 22000;                                      /* :102-114 */
    for (a = 0; a < NDOTS; a++) {
        dot[a].x = 0; dot[a].y = (s16)(2560 - dropper); dot[a].z = 0; dot[a].yadd = 0;
    }
    grav = 3; gravd = 13; gravitybottom = 8105; i = -1;
    for (a = 0; a < 500; a++) {                           /* :116-123 */
        b = ms_rand() % NDOTS; c = ms_rand() % NDOTS;
        d = dot[b].x; dot[b].x = dot[c].x; dot[c].x = (s16)d;
        d = dot[b].y; dot[b].y = dot[c].y; dot[c].y = (s16)d;
        d = dot[b].z; dot[b].z = dot[c].z; dot[c].z = (s16)d;
    }
    gravity = 0; gravityd = 16;         /* ASM.ASM:19, :25 */
    frame = 0; f = 0; j = 0;            /* j = 0: C++:212 (MAIN.C leaves it unset) */
    rota = -1 * 64; rot = 0; rots = 0;  /* :84-86 */
    make_palette();
    make_depth();
    for (a = 0; a < 768; a++)           /* :150-151 DAC black */
        demo_dac[a] = 0;
    demo_dac_upload();
    for (int k = 0; k < 2; k++) {       /* both buffers: the floor, border 0 */
        draw_background();
        video_set_border(0);
        video_flip();
    }
    phase = 0; fade_w = 0; armed = 0; flip_pending = 0;
}

int minvball_frame(u32 steps70)
{
    if (flip_pending) {
        video_flip_wait();
        flip_pending = 0;
    }
    if (phase == 0) {                   /* :171-183, 2 waitb per level */
        fade_w += (int)steps70;
        int k = fade_w / 2;             /* levels set so far */
        if (k > 65) k = 65;
        if (k > 0) {
            int b = 65 - k;             /* b = 64 .. 0 */
            for (int c = 0; c < 768; c++) {
                int a = pal[c] - b;
                demo_dac[c] = (u8)(a < 0 ? 0 : a);
                pal2[c] = demo_dac[c];
            }
            demo_dac_upload();
        }
        if (k == 65)
            phase = 1;                  /* the first dis_waitb of the loop comes next */
        return 0;
    }
    /* :185-195 */
    if (frame >= 2450)
        return 1;
    if (frame > 2300) {
        for (int c = 0; c < 768; c++) demo_dac[c] = pal2[c];
        demo_dac_upload();
    }
    if (demo_musplus_reached(&armed, -4))   /* a > -4 && a < 0, reached or passed */
        return 1;
#ifdef PART_PROF
    u16 t0 = frt_read();
#endif
    for (u32 s = 0; s < steps70; s++) {
        main_step();
        dots_step();
    }
#ifdef PART_PROF
    u16 t1 = frt_read();
#endif
    draw_background();
#ifdef PART_PROF
    u16 t2 = frt_read();
#endif
    draw_dots();
#ifdef PART_PROF
    /* FRT counts (1.39 us, 12000 = 1 VBlank): M maths (per call), B floor, P dots */
    u16 t3 = frt_read();
    char buf[40], *q = buf;
    q = text_str(q, "M"); q = text_udec(q, (u16)(t1 - t0), 5);
    q = text_str(q, " B"); q = text_udec(q, (u16)(t2 - t1), 5);
    q = text_str(q, " P"); q = text_udec(q, (u16)(t3 - t2), 5);
    text_draw(4, 2, buf);
#endif
    video_flip_request();
    flip_pending = 1;
    return 0;
}
