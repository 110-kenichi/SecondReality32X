/*
 * 3DSINFLD: the wave landscape. Original: reference/SecondReality/COMAN
 * (MAIN.C, ASM.ASM, THELOOP.INC = 3DSINFLD.EXE, MAKEFILE). C++ version:
 * Parts/COMAN/COMAN_MAIN.cpp ("C++:").
 *
 * ---- The original ----
 *
 * MAIN.C doit: each frame 160 columns; column a is pixels 2a, 2a + 1
 * (ASM.ASM docopy: vbuf bytes 0..79 of a row to planes 0, 1, bytes 80..159
 * to planes 2, 3; MAIN.C:85 b = (a & 1) * 80 + (a >> 1)). docol runs
 * theloop (THELOOP.INC, made by DOLOOP.C) up the column from vbuf row
 * 199: 128 blocks (j = 0..63 one step of the wave positions, j = 64, 66
 * .. 190 two), each with its own constants (tools/make_data.py
 * coman_loop): height bx = w1[si] + w2[di] + bx add; while the ray (ax)
 * is below it the block writes colour ((bx + dx add) & 255) >> 1 to the
 * rows upwards, the ray climbing by the block's eax add a row and its
 * direction (ecx) by 2560 / 65536. eax and ecx keep the integer part in
 * the low word and the fraction in the high word (here plain fixed point,
 * shown to give the same rows: col_c).
 *
 * ASM.ASM docopy (page at 0xA000 / 0xA800 + 5 * startrise, i.e.
 * startrise rows down): screen rows 52..69 zero, rows 70..209 = vbuf rows
 * 60..199 (rows from 200 on are not shown); then vbuf rows 68..97 zero.
 * vbuf is never cleared otherwise.
 *
 * Here: every column is drawn straight into the back frame buffer, 16 bits
 * (2 pixels) a row (sh/coman_col.S; units of 2 columns shared by the two
 * SH2s); screen row = vbuf row + 10 + startrise, the rows below the image
 * into the buffer's spare lines (COMAN_BLACK). A PC model of
 * the original (MAIN.C + THELOOP.INC with the x86 flags; 4444 frames,
 * 2026-12-06) showed: the rows a column writes are contiguous from row 199
 * up, never above vbuf row 71, and every shown vbuf pixel that a frame
 * does not write is 0 in the original too (rows 68..97 cleared, the rest
 * written each frame). So a frame is: the written rows, 0 above. The rows
 * above a column's new top are zeroed down from where this buffer's top
 * was (ctop).
 *
 * Time: startrise and frame count 70 Hz frames (MAIN.C:65-72 frepeat,
 * :112 frame += dis_waitb()); rot and the wave position move one step a
 * drawn frame (:73-93, outside the frepeat loop), so as fast as the PC
 * draws: 70 a second with every retrace drawn, as the C++ version (frame
 * += demo_vsync(), one step a call). Here (user decision 2026-12-06,
 * "地形の速さ、60 歩にする"): rot and the waves move one step a VBlank, 60
 * a second (one step a drawn frame at 60 Hz, as the original drawing every
 * retrace); a late frame does the VBlanks it missed (a step is a few
 * multiplies: no cap needed) and draws the last. startrise and frame still
 * count 70 Hz frames (the s of coman_frame).
 * frame == 4 sets the same palette again (MAIN.C:66-70): nothing to do.
 *
 * Palette (MAIN.C:156-187): as the original; entries 240..255 are copied
 * there from bytes after the 16-byte combg array (out of bounds in the
 * original and the C++ version); the image uses 0..127 only (shr dl, 1),
 * so they are 0 here.
 *
 * Music waits ("reached or passed", AGENTS.md): MAIN.C:61 musplus >= 0;
 * :64 end at -7..-1; :69-72 startrise up while musplus is in -29..-1.
 * Started as the first part (START_PART 13), the C++ version skips the
 * wait of :61 (COMAN_MAIN.cpp:240-246, isDemoFirstPart); here the part
 * then starts when the music has reached its start order (parts.h
 * PART_START_ORDER_INIT; the music starts a little after the part's init).
 * (2026-12-06 hardware: with the wait the landscape came about 10 s after
 * the music.)
 */
#include "hw.h"
#include "demo.h"
#include "video.h"
#include "work.h"
#include "job.h"
#include "split.h"
#include "shared.h"
#include "parts.h"
#include "vbl.h"
#ifdef PART_PROF
#include "frt.h"
#include "text.h"
#endif

#define DATA_DOTSIN    6        /* SIN1024.INC (COMAN's is the same file) */
#define DATA_W1        37       /* W1DTA.BIN as s8 */
#define DATA_W2        38       /* W2DTA.BIN as s8 */
#define DATA_LOOP      39       /* THELOOP.INC blocks */

#define COLS           160
#define COL_UNIT       2        /* columns a unit */
#define UNITS          (COLS / COL_UNIT)

static const s16 *sin1024;
static const s8 *wt;                   /* part_work: w1[i] at 2i, w2[i] at 2i + 1
                                           (read cache-through) */
typedef struct { s16 bxa, dxa; u32 inc; } coman_blk;
static coman_blk blk[128];

/* the frame's job, read by the slave too (written before split_post) */
static struct {
    u16 xw, yw;                         /* MAIN.C:80 xw, yw */
    s16 hide;                           /* vbuf rows below the image: 10 + startrise */
    u8 buf;
    s16 xs[COLS], ys[COLS];             /* xa & ~1, ya & ~1 */
    const s8 *t;                        /* wt (COMAN_DIAG: by turns) */
    u8 cm;                              /* COMAN_DIAG: the column's way */
} cj;
static u8 ctop[2][COLS];                /* the buffer's top row of a column (200: none) */

static int startrise, frame;
static s16 rot, rot2, xwav, ywav;

#ifdef PART_PROF
static u16 t_draw, t_max, n_over;
#endif
#ifdef COMAN_DIAG       /* with PART_PROF: line 3 T / C, avg and max */
static u32 dg_m, dg_n_all, dg_sum[4], dg_n[4], dg_max[4], dg_mu, dg_musum;
u32 coman_col_ns(const void *), coman_col_sm(const void *), coman_col_nssm(const void *);
#endif

enum { P_WAIT, P_RUN, P_DONE };
static int phase, armed, flip_pending, bb;
static u32 vlast;                       /* VBlank of the last motion step */

static u16 pal16[256];
static u8 pal[768];

/* frame buffer layout of the part: the image lines as usual; the rows a
 * column writes below the image (vbuf rows shown at screen row >= 200,
 * up to 199 + 10 + 160) go to the lines after it, so the black line the
 * border lines show is moved to the end of the buffer */
#define COMAN_BLACK   0x1FE00
#define FB16(y)       ((volatile u16 *)IMG_LINE(y))

/* ---- one column (THELOOP.INC) ---- */

typedef struct {
    u32 s, d;                           /* si, di + 1 (the low words count) */
    u32 xs, ys;                         /* xsina1, ysina1 */
    volatile u16 *p;                    /* the word of vbuf row 199 */
    const s8 *t;                        /* wt */
    const coman_blk *blk;
} coman_col_args;
u32 coman_col_asm(const coman_col_args *a);     /* sh/coman_col.S */

/* THELOOP.INC keeps eax / ecx with the integer in the low word and the
 * fraction in the high word; its adds (add eax, x; adc ax, 0 / add eax,
 * ecx; [adc eax, ecx;] adc ax, -1 / the ecx adds) differ from plain fixed
 * point adds only when the integer part carries into the fraction (ax or
 * cx near 0). Here: V = ax << 16 | fraction, a plain 32-bit add each:
 *   row:        V += inc swapped (eax add);   ecx += 0x0A00 (a row)
 *   seeko (m1): V += ecx swapped - 65535 (add eax, ecx; adc ax, -1 with
 *               the integer carry 1 of a negative ax)
 *   seeko (m2): V += 2 * ecx swapped - 65534
 * kept as K = the seeko add (K += 0x0A00 / 0x1400 a row). Block 0 cannot
 * hit (bx <= 41 + 63 - 240 < 0 = ax; W1 / W2 maxima, THELOOP.INC _@seek0),
 * so it is only its seeko: eax 0EC00FFF9h (V 0FFF9EC00h). A PC model of
 * the asm with the x86 flags against this, for every column of all 4444
 * frames the part can show (2026-12-06): the same rows and colours. */
#define COMAN_V0   0xFFF9EC00u
#define COMAN_K1   (0xFFFAEC00u - 65535u)

/* the C version of sh/coman_col.S (the host harness checks this one;
 * COMAN_SELFTEST compares the two on the SH-2). Rows go up by `up` words
 * a row (the frame buffer: -160). Returns the word above the last row. */
static RAMCODE volatile u16 *col_c(const coman_col_args *ca, s32 up)
{
    const s8 *t = ca->t;
    u32 s = ca->s + ca->xs, d = ca->d + ca->ys;    /* block 0 */
    u32 xs = ca->xs, ys = ca->ys;
    u32 v = COMAN_V0, kk = COMAN_K1, step = 0x0A00;
    volatile u16 *p = ca->p;
    for (int k = 1; k < 128; k++) {
        const coman_blk *b = &ca->blk[k];
        if (k == 64) {                  /* xsina2, ysina2; two ecx adds */
            xs <<= 1;
            ys <<= 1;
            kk = 2 * kk + 0x10000u;
            step = 0x1400;
        }
        s += xs;
        d += ys;
        s32 bx = t[(u16)s] + t[(u16)d] + b->bxa;
        if ((s32)v < (s32)((u32)bx << 16)) {
            u16 c = (u16)((((u32)(bx + b->dxa) & 0xFF) >> 1) * 0x0101u);
            u32 x = b->inc << 16 | b->inc >> 16;
            do {
                v += x;
                *p = c;
                p += up;
                kk += step;
            } while ((s32)v < (s32)((u32)bx << 16));
        }
        v += kk;
    }
    return p;
}

#ifdef COMAN_SELFTEST
/* cache-through counters (both CPUs draw) */
static u32 st_bad, st_cols;
#define ST_BAD  (*(volatile u32 *)((u32)&st_bad | 0x20000000))
#define ST_COLS (*(volatile u32 *)((u32)&st_cols | 0x20000000))
#endif

static RAMCODE void column(u32 a)
{
    coman_col_args ca;
    ca.s = (u32)(cj.xw & ~1);
    ca.d = (u32)(cj.yw & ~1) + 1;
    ca.xs = (u32)(s32)cj.xs[a];
    ca.ys = (u32)(s32)cj.ys[a];
    ca.p = FB16(199 + cj.hide) + a;
    ca.t = cj.t;
    ca.blk = blk;
#if defined(__sh__) || defined(__SH2__)
#ifdef COMAN_DIAG
    volatile u16 *p = (volatile u16 *)(cj.cm == 1 ? coman_col_ns(&ca)
                                       : cj.cm == 2 ? coman_col_sm(&ca)
                                       : cj.cm == 3 ? coman_col_nssm(&ca)
                                       : coman_col_asm(&ca));
#else
    volatile u16 *p = (volatile u16 *)coman_col_asm(&ca);
#endif
#ifdef COMAN_SELFTEST
    {
        u16 r[400];                     /* (in the stack: both CPUs) */
        coman_col_args cb = ca;
        cb.p = (volatile u16 *)(r + 399);
        volatile u16 *q = col_c(&cb, -1);
        u32 n = (u32)((r + 399) - (u16 *)q), bad = (u32)(ca.p - p) != n * (IMG_W / 2);
        for (u32 i = 0; !bad && i < n; i++)
            if (ca.p[-(s32)i * (IMG_W / 2)] != r[399 - i])
                bad = 1;
        ST_COLS = ST_COLS + 1;
        if (bad)
            ST_BAD = ST_BAD + 1;
    }
#endif
#else
    volatile u16 *p = col_c(&ca, -(IMG_W / 2));
#endif
    /* rows above the new top that this buffer showed: 0 */
    u32 row = (u32)(p - FB16(0) - a) / (IMG_W / 2);   /* above the last row */
    u32 nt = row + 1 < 200 ? row + 1 : 200;
    u8 *ct = &ctop[cj.buf][a];
    for (u32 y = *ct; y < nt; y++)
        FB16(y)[a] = 0;
    *ct = (u8)nt;
}

static RAMCODE void unit(u32 u)
{
    for (u32 i = 0; i < COL_UNIT; i++)
        column(u * COL_UNIT + i);
}

RAMCODE void coman_slave(u32 kind, u32 a, const void *b, u32 seq)
{
    (void)kind; (void)a; (void)b;
    u32 tag = SPLIT_SLAVE_TAG(seq);
    cache_purge();
    SPLIT(1, tag, UNITS, unit(u), );
}

/* ---- MAIN.C doit ---- */

/* MAIN.C:77-84: the rotation of this frame; xa, ya of column a */
static int rsin, rcos, rsin2, rcos2;
static void rotation(void)
{
    rot2 = (s16)(rot2 + 4);
    rot = (s16)(rot + sin1024[rot2 & 1023] / 15);
    int r = rot >> 3;
    rsin = sin1024[r & 1023];
    rcos = sin1024[(r + 256) & 1023];
    rsin2 = sin1024[(r + 177) & 1023];
    rcos2 = sin1024[(r + 177 + 256) & 1023];
}

static s16 col_xa(int a)                /* :87-88 (int: 16 bits) */
{
    int x = a - 80, y = 160;
    return (s16)((s32)(x * rcos + y * rsin) / 256);
}

static s16 col_ya(int a)
{
    int x = a - 80, y = 160;
    return (s16)((s32)(y * rcos2 - x * rsin2) / 256);
}

static void draw(void)
{
    cj.xw = (u16)xwav;
    cj.yw = (u16)ywav;
    cj.hide = (s16)(10 + startrise);
    cj.buf = (u8)bb;
    cj.t = wt;
#ifdef COMAN_DIAG
    /* measurement, frame by frame by turns: 0 as it is, 1 no frame
     * buffer stores, 2 the wave reads from 256 cached bytes of the table,
     * 3 both (wrong pictures in 1-3). 2026-12-06 hardware, cache-through /
     * cached table by turns: T 30760 / 32119, C 33697 / 37010 (avg / max) */
    dg_m = dg_n_all++ & 3;
    cj.cm = (u8)dg_m;
    if (dg_m >= 2)
        cj.t = (const s8 *)part_work;
#endif
    for (int a = 0; a < COLS; a++) {
        cj.xs[a] = (s16)(col_xa(a) & ~1);
        cj.ys[a] = (s16)(col_ya(a) & ~1);
    }
    split_post(JOB_COMAN, 0, 0, UNITS);
#ifdef COMAN_DIAG
    dg_mu = 0;                          /* the master's units */
    u32 w = SPLIT(0, 0, UNITS, { unit(u); dg_mu++; }, );
    SPLIT_REST(w, UNITS, { unit(u); dg_mu++; });
#else
    u32 w = SPLIT(0, 0, UNITS, unit(u), );
    SPLIT_REST(w, UNITS, unit(u));
#endif
}

/* ---- the part ---- */

static void make_palette(void)          /* MAIN.C:156-187 */
{
    for (int a = 0; a < 768; a++)
        pal[a] = 0;
    for (int a = 0; a < 256; a++) {
        int uc = (223 - a * 22 / 26) * 3, b;
        b = (230 - a) / 4;
        b += sin1024[a * 4 & 1023] / 32;
        if (b < 0) b = 0;
        if (b > 63) b = 63;
        pal[uc + 1] = (u8)b;
        b = (255 - a) / 3;
        if (b > 63) b = 63;
        pal[uc + 2] = (u8)b;
        b = a - 220;
        if (b < 0) b = -b;
        if (b > 40) b = 40;
        b = 40 - b;
        pal[uc + 0] = (u8)(b / 3);
    }
    for (int a = 0; a < 768 - 16 * 3; a++) {
        int b = pal[a] * 9 / 6;
        if (b > 63) b = 63;
        pal[a] = (u8)b;
    }
    for (int a = 0; a < 24; a++) {
        int uc = (255 - a) * 3, b = a - 4;
        if (b < 0) b = 0;
        pal[uc + 0] = (u8)(b / 2);
        pal[uc + 1] = 0;
        pal[uc + 2] = 0;
    }
    pal[0] = pal[1] = pal[2] = 0;
    for (int x = (256 - 16) * 3; x < 768; x++)  /* combg[16 + x]: see the top */
        pal[x] = 0;
    for (int i = 0; i < 256; i++) {
        const u8 *c = &pal[i * 3];
        pal16[i] = (u16)((c[0] >> 1) | (c[1] >> 1) << 5 | (c[2] >> 1) << 10);
    }
}

/* the line table (see COMAN_BLACK) and the moved black line */
static void coman_lines(void)
{
    volatile u16 *lt = MARS_FRAMEBUFFER;
    for (int i = 0; i < 256; i++) {
        int y = i - IMG_TOP;
        u32 byte = (y >= 0 && y < IMG_H) ? IMG_BYTE + (u32)y * IMG_W : COMAN_BLACK;
        lt[i] = (u16)(byte >> 1);
    }
    volatile u32 *b = (volatile u32 *)(0x24000000 + COMAN_BLACK);
    for (int i = 0; i < IMG_W / 4; i++)
        b[i] = 0;
}

void coman_init(void)
{
    sin1024 = (const s16 *)demo_data(DATA_DOTSIN, 0);
    {                                   /* w1, w2 interleaved */
        u8 *w = (u8 *)part_work;
        const u8 *s1 = demo_data(DATA_W1, 0), *s2 = demo_data(DATA_W2, 0);
        for (int i = 0; i < 32768; i++) {
            w[2 * i] = s1[i];
            w[2 * i + 1] = s2[i];
        }
    }
    /* cache-through: the rays jump about the 64 KB (ares 2026-12-06,
     * the first asm version: 23000 counts a frame cached, 14800 not) */
    wt = (const s8 *)CACHE_THROUGH(part_work);
    {
        const u8 *d = demo_data(DATA_LOOP, 0);
        for (int k = 0; k < 128; k++, d += 8) {
            blk[k].bxa = (s16)(d[0] << 8 | d[1]);
            blk[k].dxa = (s16)(d[2] << 8 | d[3]);
            blk[k].inc = (u32)d[4] << 24 | (u32)d[5] << 16 | (u32)d[6] << 8 | d[7];
        }
    }
    make_palette();
    for (int i = 0; i < 2; i++) {       /* ASM.ASM inittwk: both pages 0 */
        video_fill(0);
        coman_lines();
        video_flip();
        for (int a = 0; a < COLS; a++)
            ctop[i][a] = 200;
    }
    bb = 0;
    video_set_palette(pal16, 0, 256);   /* MAIN.C:216-217 */
#ifdef PART_PROF
    {
        static const u16 tp[2] = { COLOR(31, 0, 0), COLOR(0, 0, 8) };
        video_set_palette(tp, PAL_TEXT_FG, 2);
    }
    t_max = n_over = 0;
#endif
    startrise = 160;                    /* MAIN.C:49-57 */
    frame = 0;
    rot = rot2 = 0;
    xwav = ywav = 0;
    phase = P_WAIT;
    armed = 0;
    flip_pending = 0;
}

/* the part's own line table (and frame buffer use) back to the usual
 * layout for the next part, both buffers black (the moved black line;
 * the spare lines wrote over the usual one: COMAN_BLACK) */
static void std_layout(void)
{
    if (flip_pending) {
        video_flip_wait();
        flip_pending = 0;
    }
    for (int k = 0; k < 2; k++) {
        video_fill(0);
        video_set_border(0);
        video_std_lines();
        video_flip();
    }
}

int coman_frame(u32 s)
{
    if (flip_pending) {
        video_flip_wait();
        flip_pending = 0;
        bb ^= 1;
    }
    if (phase == P_WAIT) {              /* :61 */
        if (demo_first) {               /* C++: no wait (see the top) */
            static const u8 so[] = PART_START_ORDER_INIT;
            if (!demo_mus_reached(so[PART_3DSINFLD], 0))
                return 0;
        } else if (demo_musplus() < 0) {
            return 0;
        }
        phase = P_RUN;
        vlast = g_vbl.count - 1;        /* the first frame: one step */
    }
    if (phase != P_RUN)
        return 1;
    int a = demo_musplus();
    if (frame >= 4444 || demo_musplus_reached(&armed, -8)) {   /* :62, :64 */
        phase = P_DONE;
        std_layout();
        return 1;
    }
    if (s == 0)
        return 0;
#ifdef PART_PROF
    u16 t0 = frt_read();
#endif
    for (u32 i = 0; i < s; i++) {
        if (a > -30 && a < 0) {         /* :67-80 one 70 Hz frame */
            if (startrise < 160)
                startrise++;
        }
        if (frame < 400 && startrise > 0)
            startrise--;
        frame++;
    }
    u32 now = g_vbl.count, v = now - vlast;  /* motion steps: VBlanks */
    vlast = now;
    if (v == 0)
        v = 1;
    for (u32 i = 0; i < v; i++) {
        rotation();
        if (i + 1 < v) {                /* not drawn: xwav, ywav (:89-93) */
            xwav = (s16)(xwav + col_xa(80) * 4);
            ywav = (s16)(ywav + col_ya(80) * 4);
        }
    }
    draw();
    xwav = (s16)(xwav + col_xa(80) * 4);
    ywav = (s16)(ywav + col_ya(80) * 4);
#ifdef PART_PROF
    t_draw = (u16)(frt_read() - t0);
    if (t_draw > t_max)
        t_max = t_draw;
    if (t_draw > 12000)
        n_over++;
    {
#ifdef COMAN_DIAG
        dg_sum[dg_m] += t_draw;
        dg_n[dg_m]++;
        if (dg_m == 0)
            dg_musum += dg_mu;
        if (t_draw > dg_max[dg_m])
            dg_max[dg_m] = t_draw;
#define COMAN_PROF_LINES 3
#else
#define COMAN_PROF_LINES 2
#endif
        for (int y = 2; y < 2 + COMAN_PROF_LINES * TEXT_CH; y++) {
            volatile u32 *d = (volatile u32 *)IMG_LINE(y);
            for (int i = 0; i < IMG_W / 4; i++)
                d[i] = 0;
        }
        char buf[40], *q = buf;
        q = text_str(q, "A"); q = text_udec(q, t_draw, 1);
        q = text_str(q, " X"); q = text_udec(q, t_max, 1);
        q = text_str(q, " F"); q = text_udec(q, SHARED->s_mix_late, 1);
        q = text_str(q, " U"); q = text_udec(q, SHARED->s_underruns, 1);
        text_draw(4, 2, buf);
        q = buf;
        q = text_str(q, "O"); q = text_udec(q, n_over, 1);
        q = text_str(q, " R"); q = text_udec(q, (u32)startrise, 1);
        q = text_str(q, " M"); q = text_udec(q, (u32)(a + 32), 1);
#ifdef COMAN_SELFTEST
        q = text_str(q, " S"); q = text_udec(q, ST_BAD, 1);
        q = text_str(q, " "); q = text_udec(q, ST_COLS, 1);
#endif
        text_draw(4, 2 + TEXT_CH, buf);
#ifdef COMAN_DIAG
        q = buf;                        /* the ways' averages; K the */
        q = text_str(q, "K");           /* master's units of 80 (way 0) */
        q = text_udec(q, dg_musum / (dg_n[0] ? dg_n[0] : 1), 1);
        for (int i = 0; i < 4; i++) {
            q = text_str(q, " ");
            q = text_udec(q, dg_sum[i] / (dg_n[i] ? dg_n[i] : 1), 1);
        }
        text_draw(4, 2 + 2 * TEXT_CH, buf);
#endif
    }
#endif
    video_flip_request();
    flip_pending = 1;
    return 0;
}
