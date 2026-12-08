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
 * shown to give the same rows: run_c).
 *
 * ASM.ASM docopy (page at 0xA000 / 0xA800 + 5 * startrise, i.e.
 * startrise rows down): screen rows 52..69 zero, rows 70..209 = vbuf rows
 * 60..199 (rows from 200 on are not shown); then vbuf rows 68..97 zero.
 * vbuf is never cleared otherwise.
 *
 * Here: every column is drawn straight into the back frame buffer, 16 bits
 * (2 pixels) a row (sh/coman_col.S; units of 16 columns shared by the two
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
#define DATA_W2S       56       /* COMAN_A: w2 from WAVE.H */

#define COLS           160
#define COL_UNIT       16       /* columns a unit (sh/coman_col.S: cache) */
#define UNITS          (COLS / COL_UNIT)

static const s16 *sin1024;
static const s8 *wt;                   /* the tables' base (coman_init; cached) */
typedef struct { s16 bxa, dxa; u32 inc; } coman_blk;
static coman_blk blk[128];

/* the frame's job, read by the slave too (written before split_post) */
static struct {
    u16 xw, yw;                         /* MAIN.C:80 xw, yw */
    s16 hide;                           /* vbuf rows below the image: 10 + startrise */
    u8 buf;
    s16 xs[COLS], ys[COLS];             /* xa & ~1, ya & ~1 */
    const s8 *t;                        /* wt */
} cj;
static u8 ctop[2][COLS];                /* the buffer's top row of a column (200: none) */

static int startrise, frame;
static s16 rot, rot2, xwav, ywav;

#ifdef PART_PROF
static u16 t_draw, t_max, n_over;
static u32 t_sum, t_n;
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

/* ---- the columns (THELOOP.INC) ---- */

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
 * frames the part can show (2026-12-06): the same rows and colours.
 *
 * The wave positions: si (even) reads w1[si / 2], di (odd) w2[di / 2],
 * both 16 bits. Kept halved, s' = si / 2 and d' = di / 2 with the halved
 * adds, 16 bits: the tables are written twice (64 KB each), so that
 * table[s'] = w1[s' & 32767] (s' = si / 2 mod 32768 as it must be). S, D
 * hold them in the high word, so that swap.w gives the offset from base
 * with the low word: S = s' << 16 (w1 at base), D = d' << 16 | 1 (w2 at
 * base + 65536).
 *
 * COMAN_A (case A of 2026-12-06): w2 is not read but made from WAVE.H as
 * MAIN.C:191-195 (data 56, tools/make_data.py coman_w2small, checked there
 * against W2DTA.BIN): i = d', k1 = (5 i >> 5) & 1023, k2 = (i >> 4) & 1023,
 * w2 = T[a[1024 + k1] + a[3072 + k2]] with the small tables at base and w1
 * at base - 65536 (S = s' << 16 | 0xFFFF). D = R1 = 5 i << 17 (k1 = R1 >>
 * 22; 5 i mod 32768 as i is mod 32768), R2 = i << 18 (k2 = R2 >> 22). */
#define COMAN_V0   0xFFF9EC00u
#define COMAN_K1   (0xFFFAEC00u - 65535u)

typedef struct {
    u32 s, d, xs, ys;                   /* S, D and their adds */
    u32 v, kk, step;                    /* V, K, K's add a row */
    volatile u16 *p;                    /* the frame buffer word of the next row */
#ifdef COMAN_A
    u32 r2, dr2;                        /* R2 and its add */
#endif
} coman_st;
void coman_run(coman_st *c, const coman_blk *b, u32 n, const s8 *base);   /* sh/coman_col.S */

#ifdef COMAN_A
#define COMAN_SLO   0xFFFFu
#else
#define COMAN_SLO   0u
#endif

/* the C version of sh/coman_col.S (the host harness checks this one;
 * COMAN_SELFTEST compares the two on the SH-2). Rows go up by `up` words
 * a row (the frame buffer: -160). In ROM: .bss has no room for it in
 * SDRAM (the SH-2 runs it only in COMAN_SELFTEST). */
static void run_c(coman_st *c, const coman_blk *b, u32 n, const s8 *base, s32 up)
{
    u32 s = c->s, d = c->d, v = c->v, kk = c->kk;
    volatile u16 *p = c->p;
#ifdef COMAN_A
    u32 r2 = c->r2;
#endif
    for (; n; n--, b++) {
        s += c->xs;
        d += c->ys;
        s32 bx = base[(s32)(s << 16 | s >> 16)];
#ifdef COMAN_A
        r2 += c->dr2;
        u32 i1 = (d >> 1 | 0x80000000u) >> 21, i2 = (r2 >> 2 | 0xC0000000u) >> 20;
        bx += base[base[i1] + base[i2]];
#else
        bx += base[(s32)(d << 16 | d >> 16)];
#endif
        bx += b->bxa;
        if ((s32)v < (s32)((u32)bx << 16)) {
            u16 col = (u16)((((u32)(bx + b->dxa) & 0xFF) >> 1) * 0x0101u);
            u32 x = b->inc << 16 | b->inc >> 16;
            do {
                v += x;
                *p = col;
                p += up;
                kk += c->step;
            } while ((s32)v < (s32)((u32)bx << 16));
        }
        v += kk;
    }
    c->s = s;
    c->d = d;
    c->v = v;
    c->kk = kk;
    c->p = p;
#ifdef COMAN_A
    c->r2 = r2;
#endif
}

#ifdef COMAN_SELFTEST
/* cache-through counters (both CPUs draw) */
static u32 st_bad, st_cols;
#define ST_BAD  (*(volatile u32 *)((u32)&st_bad | 0x20000000))
#define ST_COLS (*(volatile u32 *)((u32)&st_cols | 0x20000000))
#endif

/* the state of column a before block 1 (block 0: only its seeko) */
static RAMCODE void col_start(coman_st *c, u32 a)
{
    s32 xh = cj.xs[a] >> 1, yh = cj.ys[a] >> 1;     /* even: exact */
    u32 s = (u16)((cj.xw & ~1) + cj.xs[a]) >> 1;    /* si / 2 */
    u32 i = (u16)((cj.yw & ~1) + 1 + cj.ys[a]) >> 1; /* di / 2 */
    c->s = s << 16 | COMAN_SLO;
    c->xs = (u32)xh << 16;
#ifdef COMAN_A
    c->d = 5 * i << 17;
    c->ys = (u32)(5 * yh) << 17;
    c->r2 = i << 18;
    c->dr2 = (u32)yh << 18;
#else
    c->d = i << 16 | 1;
    c->ys = (u32)yh << 16;
#endif
    c->v = COMAN_V0;
    c->kk = COMAN_K1;
    c->step = 0x0A00;
    c->p = FB16(199 + cj.hide) + a;
}

/* blocks 64 on: xsina2 = 2 xsina1 (two ecx adds a seeko) */
static RAMCODE void col_half(coman_st *c)
{
    c->xs <<= 1;
    c->ys <<= 1;
#ifdef COMAN_A
    c->dr2 <<= 1;
#endif
    c->kk = 2 * c->kk + 0x10000u;
    c->step = 0x1400;
}

/* a unit: COL_UNIT columns, block range by block range (cache): blocks
 * 1..32, 33..63, 64..95, 96..127 (range r from rng(r) to rng(r + 1)) */
#define RNG(r)  ((r) == 0 ? 1u : (r) == 1 ? 33u : 32u * (r))
#ifdef COMAN_SELFTEST
#define UNIT_CODE                       /* ROM: no room in SDRAM */
#else
#define UNIT_CODE RAMCODE
#endif

/* tag: the slave's job tag (0: the master). The slave mixes a piece of
 * sound between the ranges too, while the master has 2 units or more
 * before u (sh/split.h SPLIT_MIX: between units only, with 10 units it
 * mixed rarely; ares 2026-12-08, 16-column units: F 0 -> 75 in 20 s) */
static UNIT_CODE void unit(u32 u, u32 tag)
{
    coman_st st[COL_UNIT];              /* (the stack: .bss is full) */
    u32 a0 = u * COL_UNIT;
    for (u32 i = 0; i < COL_UNIT; i++)
        col_start(&st[i], a0 + i);
#ifdef COMAN_SELFTEST
    coman_st st0[COL_UNIT];
    for (u32 i = 0; i < COL_UNIT; i++)
        st0[i] = st[i];
#endif
    for (int r = 0; r < 4; r++) {
        const coman_blk *b = &blk[RNG(r)];
        u32 n = (r == 3 ? 128u : RNG(r + 1)) - RNG(r);
        for (u32 i = 0; i < COL_UNIT; i++) {
            if (r == 2)
                col_half(&st[i]);
#if defined(__sh__) || defined(__SH2__)
            coman_run(&st[i], b, n, cj.t);
#else
            run_c(&st[i], b, n, cj.t, -(IMG_W / 2));
#endif
        }
        if (tag && mixer_pending()) {
            u32 m = SPLIT_CT(split_lo);
            if (SPLIT_TAG(m) == tag && u >= SPLIT_NUM(m) + 2)
                mixer_poll_piece();
        }
    }
    for (u32 i = 0; i < COL_UNIT; i++) {
        u32 a = a0 + i;
        volatile u16 *p = st[i].p;
#ifdef COMAN_SELFTEST
        {
            u16 rw[400];                /* (in the stack: both CPUs) */
            coman_st c = st0[i];
            volatile u16 *p0 = c.p;
            c.p = (volatile u16 *)(rw + 399);
            for (int r = 0; r < 4; r++) {
                if (r == 2)
                    col_half(&c);
                run_c(&c, &blk[RNG(r)], (r == 3 ? 128u : RNG(r + 1)) - RNG(r), cj.t, -1);
            }
            u32 nr = (u32)((rw + 399) - (u16 *)c.p);
            u32 bad = (u32)(p0 - p) != nr * (IMG_W / 2) || c.v != st[i].v
                      || c.s != st[i].s || c.d != st[i].d;
            for (u32 k = 0; !bad && k < nr; k++)
                if (p0[-(s32)k * (IMG_W / 2)] != rw[399 - k])
                    bad = 1;
            ST_COLS = ST_COLS + 1;
            if (bad)
                ST_BAD = ST_BAD + 1;
        }
#endif
        /* rows above the new top that this buffer showed: 0 */
        u32 row = (u32)(p - FB16(0) - a) / (IMG_W / 2);   /* above the last row */
        u32 nt = row + 1 < 200 ? row + 1 : 200;
        u8 *ct = &ctop[cj.buf][a];
        for (u32 y = *ct; y < nt; y++)
            FB16(y)[a] = 0;
        *ct = (u8)nt;
    }
}

RAMCODE void coman_slave(u32 kind, u32 a, const void *b, u32 seq)
{
    (void)kind; (void)a; (void)b;
    u32 tag = SPLIT_SLAVE_TAG(seq);
    cache_purge();
    SPLIT(1, tag, UNITS, unit(u, tag), );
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
    for (int a = 0; a < COLS; a++) {
        cj.xs[a] = (s16)(col_xa(a) & ~1);
        cj.ys[a] = (s16)(col_ya(a) & ~1);
    }
    split_post(JOB_COMAN, 0, 0, UNITS);
    u32 w = SPLIT(0, 0, UNITS, unit(u, 0), );
    SPLIT_REST(w, UNITS, unit(u, 0));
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
    {
        /* part_work (cached): w1 twice at 0 (64 KB); then w2 twice at
         * 64 KB, or COMAN_A the small tables at 64 KB (see run_c). The
         * slave purges its cache at each job. (2026-12-06 with the
         * column by column order: cached 23000, cache-through 14800 in
         * ares; the columns of a unit block range by block range read
         * the same lines, PC model of the SH7604 cache: 0.89 misses a
         * block column by column, 0.34 so) */
        u8 *w = (u8 *)part_work;
        const u8 *s1 = demo_data(DATA_W1, 0);
        for (int i = 0; i < 65536; i++)
            w[i] = s1[i & 32767];
#ifdef COMAN_A
        const u8 *t = demo_data(DATA_W2S, 0);
        for (int i = 0; i < 4096; i++)
            w[65536 + i] = t[i];
        wt = (const s8 *)(w + 65536);
#else
        const u8 *s2 = demo_data(DATA_W2, 0);
        for (int i = 0; i < 65536; i++)
            w[65536 + i] = s2[i & 32767];
        wt = (const s8 *)w;
#endif
    }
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
    t_sum = t_n = 0;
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
    t_sum += t_draw;
    t_n++;
    {
#define COMAN_PROF_LINES 2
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
        q = text_str(q, " G"); q = text_udec(q, t_sum / t_n, 1);
#ifdef COMAN_SELFTEST
        q = text_str(q, " S"); q = text_udec(q, ST_BAD, 1);
        q = text_str(q, " "); q = text_udec(q, ST_COLS, 1);
#endif
        text_draw(4, 2 + TEXT_CH, buf);
    }
#endif
    video_flip_request();
    flip_pending = 1;
    return 0;
}
