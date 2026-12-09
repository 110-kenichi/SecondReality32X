/*
 * LNS&ZOOM: the picture wiped in, the lens moving over it, then the
 * rotating zoom of the picture.
 * Original: reference/SecondReality/LENS/MAIN.C and ASM.ASM (LNS&ZOOM.EXE,
 * DOOBJS.BAT: LENS.EX0..EX4, EXP, EXB). C++ version:
 * Parts/LENS/LENS_MAIN.cpp ("C++:").
 *
 * MAIN.C, step by step:
 *   main :327-385  palette: LENS.EXB's 64 colours, 64..255 = those plus
 *                  the lens's three tints (LENS.EX0, clamped to 63); the
 *                  fade tables; rotpic; waitb; whole palette; part1;
 *                  wait while dis_musplus() < -20; dis_waitb; part2; part3
 *   part1 :90-133  wait while dis_musplus() < -6 (see "Music waits");
 *                  waitb; 300 frames; while frame < 80, each loop 6 steps
 *                  of the two wipe lines per row: pixel = picture
 *   part2 :135-183 until uframe 715: palette 64..255 = fade2[a], a =
 *                  (uframe - 32) / 2 (0 before 32), while uframe < 96;
 *                  the lens at path1[frame]; uframe += waitb, frame +=
 *                  min(that, 3); then until uframe 720
 *   part3 :185-276 rotpic90 = rotpic turned (in back's memory); waitb;
 *                  inittwk (palette and screen 0, 320x100 rows each shown
 *                  4 times of 400 lines, ASM.ASM:244-292); until frame 2000
 *                  or dis_musplus() > -4: rotate(path2[frame]); frame +=
 *                  waitb; palette 0..63: fade rows 64 + frame while frame
 *                  < 16 (white flash down), rows (frame - 1872) / 2 after
 *                  1872 (to white); at the end all 256 colours 63
 *
 * Picture: LENS.EXB's palette with the release picture (tools/make_data.py
 * lens_picture: LENS.EXB's own picture is an earlier one).
 *
 * Screen. Part 1 and 2 (mode 13h, one page) draw on the screen; here the
 * two frame buffers:
 *   - part 1 writes picture pixels only (each pixel once, and the screen
 *     starts at 0, so a lost byte write of 0 changes nothing, AGENTS.md).
 *     The steps of a call are done again on the other buffer at the next
 *     call: a buffer gets the last call's steps and this call's, from the
 *     wipe state it was drawn to (w1, w2). The 480 steps reach every
 *     pixel (worked out 2026-12-06 with the original's 16-bit ints), so
 *     after part 1 both buffers hold the picture. Every write is pixel =
 *     picture at the same place, so the order of the writes does not
 *     matter: rows are done one by one (all steps of a row), a write to
 *     the pixel just written is left out (a step moves less than a pixel:
 *     ff1a, ff2a are 16..56 of 64), and the rows are shared by the two
 *     SH2s. (2026-12-06 hardware, steps first then rows on the master
 *     alone: X 19000.)
 *   - part 2: the original draws the lens (dorow lens1, dorow2 lens2 and
 *     lens3, ASM.ASM:13-170) and dorow3 (lens4) puts back the pixels the
 *     lens of the frame before covered. Worked out 2026-12-06 (Python, the
 *     original's routines on one page): with path steps of 1 or 2 (70 Hz;
 *     here 70/60 a VBlank) nothing of an old lens is left, so the screen
 *     is the picture with the lens at its place. Here each buffer gets
 *     back the rows of its old lens (picture bytes 16..139 of each lens
 *     row; the lens writes 19..135, counted from LENS.EX1..3) and then the
 *     lens; lens4 is not needed. (With 3 steps the original left pieces of
 *     old lenses; here only when a call has 3 or more steps.) Both are
 *     shared by the two SH2s: the restore by pairs of rows, then (a second
 *     job, after all of the restore) the lens by drawlens's pairs of rows
 *     y, hig - 1 - y. No pixel is written by two pairs (LENS.EX1..3
 *     counted 2026-12-06: 58 pairs, 9451 pixels, none shared), so the
 *     order of the pairs does not matter.
 *   - part 3: the 100 rows are stored once and each shown on two lines
 *     (the line table, as the original's 4 x 400-line rows); written as
 *     32-bit words, rows shared by the master and the slave (sh/split.h).
 *
 * rotate (ASM.ASM:340-466), here per row: x, y (16.16) start at the path's
 * x, y; xadd, yadd = xa, ya << 6; when |xa| > |ya| the picture turned by 90
 * degrees is used (rotpic90) with xadd = -ya, yadd = xa, x = -y, y = x.
 * Along a row, texel k (k = 0..159, pixels 2k, 2k + 1) is at the offset
 * of k + 1 steps of (low byte += yadd, high byte -= xadd) in 8.16 (only
 * bits 16..23 of the integer part kept); then xadd, yadd *= 307 / 256 (the
 * aspect); row r (0..99) adds r + 1 times (xadd, yadd) to (x, y), its base
 * is (y >> 16) << 8 | (x >> 16) & 255, and the texel is rotpic[(base +
 * offset) & 0xFFFF] (16-bit address arithmetic, so x carries into y).
 *
 * Time: 70 Hz frames from sh/demo.c (70/60 a VBlank). One drawing a call,
 * as the original draws once a loop; part 1's wipe does its 6 steps per
 * 70 Hz frame (the original's loop at 70 Hz on a fast PC). Palettes are
 * uploaded at the call after the drawing they go with (after its flip).
 *
 * Music waits ("reached or passed", AGENTS.md): part1's start, MAIN.C:105
 * "if(dis_musplus>-30)" compares the function's address, not a call; as
 * the C++ version (C++:302-306) the call is used: wait for >= -6 when it
 * is > -30 at the start. :380 wait for >= -20. :213 end at > -4.
 *
 * Amiga port (src/m2/parts/lens.c): own waits (music positions measured
 * in WinUAE, user decisions); not used for values here.
 */
#include "demo.h"
#include "video.h"
#include "work.h"
#include "job.h"
#include "split.h"
#ifdef PART_PROF
#include "frt.h"
#include "text.h"
#include "shared.h"
#endif

#define DATA_LENSPIC  23        /* palette 768 (0..63) + 320 x 200 */
#define DATA_LENSEX0  24        /* LENS.EX0: s16 wid, hig (LE), 3 x RGB */
#define DATA_LENSEX1  25        /* LENS.EX1..3 as big-endian s16 */
#define DATA_LENSEX2  26
#define DATA_LENSEX3  27
#define DATA_LENSEXP  28        /* LENS.EXP as big-endian s16 */
#define EX1_WORDS     (19588 / 2)
#define EX2_WORDS     (6860 / 2)
#define EX3_WORDS     (1538 / 2)
#define ZOOMXW        160       /* ASM.ASM:336-337 */
#define ZOOMYW        100
#define LENS_R0       16        /* restore bytes 16..139 of a lens row */
#define LENS_R1       140       /* (the lens writes 19..135, see above) */

/* part_work: back (64000 + the copy of its last 1536 bytes, MAIN.C:342) at
 * 0, the lens tables after it; in part 3 rotpic after back and rotpic90
 * over back (MAIN.C:189) */
static u8 *back, *rotpic, *rotpic90;
static s16 *lens1, *lens2, *lens3;
static const s16 *path1, *path2;
static int lenswid, lenshig, lensxs, lensys;
static u8 palette[768];

static int phase, armed, steps_first, flip_pending, pal_pending;
static int frame, uframe;
static s16 ff1a[200], ff2a[200];        /* firfade steps (MAIN.C:96-103) */
static s16 w1[200], w2[200];            /* the back buffer's wipe state */
static int g_n;                         /* steps of the last call */
static int w_cnt;                       /* steps for the back buffer */
static int bb;                          /* back buffer index */
static int lens_u[2];                   /* a buffer's lens: u of its top row */
#define NO_LENS (-1000000)

/* the jobs (lens_slave's a) */
enum { J_WIPE, J_RESTORE, J_LENS, J_ROT };
#define WIPE_ROWS     10                /* rows a wipe unit */
#define WIPE_UNITS    (200 / WIPE_ROWS)

/* a lens job: the old lens's top row, the new lens's two row bases */
static struct {
    s32 old_u, u1, u2;
} lj;

/* rotate's per-frame data, read by the slave too (written before
 * split_post, which purges the master's cache; the slave purges its own;
 * the same for lj, w1, w2 and w_cnt) */
static struct {
    const u8 *src;
    s32 x, y, xadd, yadd;
    u16 off[ZOOMXW];
} rot;

#ifdef PART_PROF
static u16 t_draw, t_max;
static u16 x_sc[4], n_over;         /* max per scene: wipe, lens, rotate, white fade */
#endif

enum { P_START, P1_WAIT, P1, P2_WAIT, P2, P2_END, P3, P_DONE };

/* ---- palettes ---- */

/* colours pal_lo..pal_hi - 1 changed since the last upload; a fade row
 * already in the DAC is not made again (fade_x, fade2_x) */
static int pal_lo, pal_hi, fade_x, fade2_x;
static u16 pal16[256];                  /* demo_dac as the 32X's colours */
/* fade rows asked for by the drawing of this call, made after its flip
 * request (off the way between the VBlank and the drawing; 2026-12-06
 * hardware: the white fade 12018 counts) */
static int fade_req, fade2_req;

static void dac_set(const u8 *p, int first, int n)   /* setpalarea */
{
    for (int i = 0; i < n * 3; i++)
        demo_dac[first * 3 + i] = p[i];
    for (int i = first; i < first + n; i++) {   /* as demo_dac_upload */
        const u8 *c = &demo_dac[i * 3];
        pal16[i] = (u16)((c[0] >> 1) | (c[1] >> 1) << 5 | (c[2] >> 1) << 10);
    }
    if (!pal_pending || first < pal_lo)
        pal_lo = first;
    if (!pal_pending || first + n > pal_hi)
        pal_hi = first + n;
    pal_pending = 1;
}

/* demo_dac_upload for the changed colours only, already converted (in
 * the frame's time before the drawing; 2026-12-06 hardware: the final
 * fade over 12000) */
static void dac_upload_changed(void)
{
    video_set_palette(pal16 + pal_lo, pal_lo, pal_hi - pal_lo);
}

/* measurement build only: the overlay's colours (text.h) stay readable
 * through the fades (2026-12-06: the final white fade hid the numbers);
 * the picture's colours 1 and 2 change with them */
static void prof_colours(void)
{
#ifdef PART_PROF
    static const u16 tp[2] = { COLOR(31, 0, 0), COLOR(0, 0, 8) };
    video_set_palette(tp, PAL_TEXT_FG, 2);
#endif
}

/* fade2 row x (MAIN.C:363-372) into colours 64..255. n / 31 as
 * n * 2115 >> 16: the same for n = 0..63 * 31 (all checked 2026-12-06) */
static void pal_fade2(int x)
{
    static u8 p[192 * 3];
    if (x == fade2_x)
        return;
    fade2_x = x;
    u32 m = (u32)(31 - x) * 2115;
    for (int y = 64 * 3, a = 0; y < 256 * 3; y++) {
        p[y - 64 * 3] = (u8)(palette[y] - ((palette[a] * m) >> 16));
        if (++a == 64 * 3)                  /* a = y % (64 * 3) */
            a = 0;
    }
    dac_set(p, 64, 192);
}

/* fade row x (MAIN.C:345-362) into colours 0..63: 0..63 towards white,
 * 64..79 the flash (palette + (79 - x) * 5) */
static void pal_fade(int x)
{
    static u8 p[64 * 3];
    if (x == fade_x)
        return;
    fade_x = x;
    for (int y = 0; y < 64 * 3; y++) {
        int a;
        if (x < 64) {
            /* (palette * (63 - x) + x * 63) / 63 = x + palette * (63 - x)
             * / 63; n / 63 as n * 2081 >> 17, the same for n = 0..63 * 63
             * (all checked 2026-12-06) */
            a = x + (int)(((u32)palette[y] * (u32)(63 - x) * 2081) >> 17);
        } else {
            a = palette[y] + (15 - (x - 64)) * 5;
            if (a > 63)
                a = 63;
        }
        p[y] = (u8)a;
    }
    dac_set(p, 0, 64);
}

/* ---- part 1: the wipe (MAIN.C:107-131) ---- */

/* w_cnt steps of one wipe line of row y from f with step a */
static RAMCODE void wipe_line(int o, s16 f, s16 a, int n)
{
    volatile u8 *fb = IMG_LINE(0);
    int last = -1;
    while (n--) {
        int p = o + (f >> 6);
        /* pixel offsets outside the screen: off the original's page */
        if (p != last && p >= 0 && p < 64000)
            fb[p] = back[p];
        last = p;
        f = (s16)(f + a);                   /* 16-bit int, as the original's */
    }
}

static RAMCODE void wipe_unit(u32 u)
{
    for (int y = (int)u * WIPE_ROWS; y < ((int)u + 1) * WIPE_ROWS; y++) {
        wipe_line(y * 320, w1[y], ff1a[y], w_cnt);
        wipe_line(y * 320, w2[y], ff2a[y], w_cnt);
    }
}

/* ---- part 2: the lens (ASM.ASM:13-170, MAIN.C:56-80) ---- */

static RAMCODE void dorow(const s16 *t, u32 u, int y, u32 m)
{
    u32 o = (u16)t[2 * y] >> 1, n = (u16)t[2 * y + 1];
    if ((s16)n < 4)                         /* ASM.ASM:39-41 */
        return;
    volatile u8 *fb = IMG_LINE(0);
    u32 di = (u + (u32)t[o]) & 0xFFFF;
    const s16 *l = t + o + 1;
    for (u32 k = 0; k < n; k++) {
        u32 d = (di + k) & 0xFFFF;
        if (d < 64000)
            fb[d] = (u8)(back[(di + (u32)l[k]) & 0xFFFF] | m);
    }
}

static RAMCODE void dorow2(const s16 *t, u32 u, int y, u32 m)
{
    u32 o = (u16)t[2 * y] >> 1, n = (u16)t[2 * y + 1];
    if (!n)
        return;
    volatile u8 *fb = IMG_LINE(0);
    u32 di = (u + (u32)t[o]) & 0xFFFF;
    const s16 *l = t + o + 1;
    for (u32 k = 0; k < n; k++, l += 2) {
        u32 d = (di + (u32)l[0]) & 0xFFFF;
        if (d < 64000)
            fb[d] = (u8)(back[(di + (u32)l[1]) & 0xFFFF] | m);
    }
}

/* the picture back where the old lens (top row lj.old_u) had its rows
 * 2r, 2r + 1 */
static RAMCODE void restore_unit(u32 r)
{
    for (int k = 2 * (int)r; k < 2 * (int)r + 2 && k < lenshig; k++) {
        s32 u = lj.old_u + k * 320;
        if (u < 0 || u > 64000)             /* not drawn (MAIN.C:65, 73) */
            continue;
        int a = (u + LENS_R0) & ~3, e = u + LENS_R1;
        if (e > 64000)
            e = 64000;
        volatile u32 *d = (volatile u32 *)(IMG_LINE(0) + a);
        const u32 *s = (const u32 *)(back + a);
        for (; a < e; a += 4)
            *d++ = *s++;
    }
}

/* drawlens (MAIN.C:56-80, lens4 left out), its loop pass y: rows y and
 * lenshig - 1 - y; u1, u2 as the original's before the loop */
static RAMCODE void lens_unit(u32 y)
{
    s32 u1 = lj.u1 + (s32)y * 320, u2 = lj.u2 - (s32)y * 320;
    int ye = lenshig - 1;
    if (u1 >= 0 && u1 <= 64000) {
        dorow(lens1, (u32)u1, (int)y, 0x40);
        dorow2(lens2, (u32)u1, (int)y, 0x80);
        dorow2(lens3, (u32)u1, (int)y, 0xC0);
    }
    if (u2 >= 0 && u2 <= 64000) {
        dorow(lens1, (u32)u2, ye - (int)y, 0x40);
        dorow2(lens2, (u32)u2, ye - (int)y, 0x80);
        dorow2(lens3, (u32)u2, ye - (int)y, 0xC0);
    }
}

/* ---- part 3: rotate (ASM.ASM:340-466) ---- */

static RAMCODE void rot_row(u32 r)
{
    s32 y = rot.y + (s32)(r + 1) * rot.yadd;
    s32 x = rot.x + (s32)(r + 1) * rot.xadd;
    u32 base = (((u32)y >> 8) & 0xFF00) | (((u32)x >> 16) & 0xFF);
    /* read as signed bytes: the same values, as the picture's colours are
     * 0..63 (LENSPIC.FINAL, checked 2026-12-06), and the SH2's byte load
     * sign-extends, so no zero-extend step (2026-12-06 hardware: the white
     * fade, zoomed out the most, 12056 counts) */
    const s8 *src = (const s8 *)rot.src;
    const u16 *off = rot.off;
    volatile u32 *d = (volatile u32 *)IMG_LINE(r);
#define ROT_PAIR(k) do {                                                        u32 t0 = src[(base + off[2 * (k)]) & 0xFFFF];                           u32 t1 = src[(base + off[2 * (k) + 1]) & 0xFFFF];                       u32 v = t0 << 16 | t1;              /* 00 t0 00 t1 */                   d[k] = v | v << 8;                  /* t0 t0 t1 t1 */               } while (0)
    for (int c = 0; c < ZOOMXW / 8; c++, off += 8, d += 4) {
        ROT_PAIR(0);
        ROT_PAIR(1);
        ROT_PAIR(2);
        ROT_PAIR(3);
    }
#undef ROT_PAIR
}

static u32 job_units(u32 j)
{
    /* lenshig: set once at the part's start, read past the cache (the
     * parts' statics share addresses: the slave's cache may hold the part
     * before's; 2026-12-09 user instruction) */
    int h = *(volatile int *)CACHE_THROUGH(&lenshig);
    return j == J_WIPE ? WIPE_UNITS : j == J_RESTORE ? (u32)(h + 1) / 2
         : j == J_LENS ? (u32)h / 2 : ZOOMYW;
}

static void (*const job_fn[4])(u32) = {
    wipe_unit, restore_unit, lens_unit, rot_row
};

RAMCODE void lens_slave(u32 kind, u32 a, const void *b, u32 seq)
{
    (void)kind; (void)b;
    u32 tag = SPLIT_SLAVE_TAG(seq);
    cache_purge();              /* the job's data as the master wrote it */
    void (*fn)(u32) = job_fn[a];
    SPLIT(1, tag, job_units(a), fn(u), );
}

/* master: job j over both SH2s, back when all of it is done */
static void run_job(u32 j)
{
    u32 n = job_units(j);
    void (*fn)(u32) = job_fn[j];
    split_post(JOB_LENS, j, 0, n);
    u32 w = SPLIT(0, 0, n, fn(u), );
    SPLIT_REST(w, n, fn(u));
}

static void rotate(int x, int y, int xa, int ya)
{
    s32 xpos = (s32)x << 16, ypos = (s32)y << 16;
    s32 xadd = (s32)xa << 6, yadd = (s32)ya << 6;
    const u8 *src = rotpic;
    if ((xadd < 0 ? -xadd : xadd) > (yadd < 0 ? -yadd : yadd)) {
        src = rotpic90;                     /* ASM.ASM:369-378 */
        s32 t = xadd;
        xadd = -yadd;
        yadd = t;
        t = xpos;
        xpos = -ypos;
        ypos = t;
    }
    /* ASM.ASM:380-418: (al, si) += yadd, (ah, di) -= xadd */
    u32 cx = (u32)yadd & 0xFFFF, bl = ((u32)yadd >> 16) & 0xFF;
    u32 nx = (u32)(-xadd);                  /* neg dx, sbb bh: -xadd */
    u32 dx = nx & 0xFFFF, bh = (nx >> 16) & 0xFF;
    u32 si = 0, di = 0, al = 0, ah = 0;
    for (int k = 0; k < ZOOMXW; k++) {
        si += cx;
        al = (al + bl + (si >> 16)) & 0xFF;
        si &= 0xFFFF;
        di += dx;
        ah = (ah + bh + (di >> 16)) & 0xFF;
        di &= 0xFFFF;
        rot.off[k] = (u16)(al | ah << 8);
    }
    /* :420-429 aspect: 32-bit product, arithmetic shift */
    rot.xadd = (s32)((u32)xadd * 307u) >> 8;
    rot.yadd = (s32)((u32)yadd * 307u) >> 8;
    rot.x = xpos;
    rot.y = ypos;
    /* the texels read cache-through (2026-12-06 hardware, build/p9prof
     * against build/p9profct: cached, 12400 counts when zoomed out the
     * most, each texel then a new cache line; cache-through, just under
     * 12000 zoomed out the most, about 11000 zoomed in) */
    src = (const u8 *)CACHE_THROUGH(src);
    rot.src = src;
    run_job(J_ROT);
}

/* inittwk on both buffers: colour 0, each row r on lines 2r and 2r + 1 */
static void rot_screen(void)
{
    for (int k = 0; k < 2; k++) {
        video_fill(0);
        video_set_border(0);
        volatile u16 *lt = MARS_FRAMEBUFFER;
        for (int i = 0; i < 256; i++) {
            int y = i - IMG_TOP;
            u32 b = (y >= 0 && y < IMG_H) ? IMG_BYTE + (u32)(y >> 1) * IMG_W
                                          : BLACK_BYTE;
            lt[i] = (u16)(b >> 1);
        }
        video_flip();
    }
}

/* ---- the part ---- */

void lens_init(void)
{
    const u8 *pic = demo_data(DATA_LENSPIC, 0);
    const u8 *ex0 = demo_data(DATA_LENSEX0, 0);
    const s16 *exp = (const s16 *)demo_data(DATA_LENSEXP, 0);
    u8 *w = (u8 *)part_work;

    back = w;
    for (int i = 0; i < 64000; i++)
        back[i] = pic[768 + i];
    for (int i = 0; i < 1536; i++)          /* MAIN.C:342 */
        back[64000 + i] = back[64000 - 1536 + i];
    lens1 = (s16 *)(w + 65536);
    lens2 = lens1 + EX1_WORDS;
    lens3 = lens2 + EX2_WORDS;
    {
        const s16 *s = (const s16 *)demo_data(DATA_LENSEX1, 0);
        for (int i = 0; i < EX1_WORDS; i++) lens1[i] = s[i];
        s = (const s16 *)demo_data(DATA_LENSEX2, 0);
        for (int i = 0; i < EX2_WORDS; i++) lens2[i] = s[i];
        s = (const s16 *)demo_data(DATA_LENSEX3, 0);
        for (int i = 0; i < EX3_WORDS; i++) lens3[i] = s[i];
    }
    path1 = exp + 2;                        /* MAIN.C:337-339 */
    path2 = exp + 2 + exp[1];
    lenswid = (s16)(ex0[0] | ex0[1] << 8);  /* :343-347 */
    lenshig = (s16)(ex0[2] | ex0[3] << 8);
    lensxs = lenswid / 2;
    lensys = lenshig / 2;

    for (int i = 0; i < 768; i++)           /* :341 */
        palette[i] = pic[i];
    for (int i = 1; i < 4; i++) {           /* :348-363 */
        const u8 *rgb = ex0 + 4 + (i - 1) * 3;
        for (int a = 0; a < 64 * 3; a += 3)
            for (int c = 0; c < 3; c++) {
                int v = rgb[c] + palette[a + c];
                palette[a + i * 64 * 3 + c] = (u8)(v > 63 ? 63 : v);
            }
    }
    for (int b = 0; b < 200; b++) {         /* :96-103 */
        ff1a[b] = (s16)((19 + b / 5 + 4) & ~7);
        ff2a[b] = (s16)((-(19 + (199 - b) / 5 + 4)) & ~7);
        w1[b] = w2[b] = (s16)(170 * 64 + (100 - b) * 50);
    }

    /* setvmode(13h): both buffers 0, the DAC black (:330-332); then the
     * whole palette (:383-384) */
    for (int k = 0; k < 2; k++) {
        video_fill(0);
        video_set_border(0);
        video_flip();
    }
    for (int i = 0; i < 768; i++)
        demo_dac[i] = palette[i];
    demo_dac_upload();
    prof_colours();

    bb = 0;
    lens_u[0] = lens_u[1] = NO_LENS;
    phase = P_START;
    armed = 0;
    flip_pending = pal_pending = 0;
    fade_x = fade2_x = -1;
    fade_req = fade2_req = -1;
    g_n = 0;
#ifdef PART_PROF
    t_max = n_over = 0;
    for (int i = 0; i < 4; i++)
        x_sc[i] = 0;
#endif
}

static int want_flip;

static void flip(void)                      /* at the end of the call */
{
    want_flip = 1;
}

/* the last call's g_n steps and this call's n on the back buffer, from its
 * state w1, w2; then w1, w2 = the state the other buffer is drawn to */
static void wipe(int n)
{
    if (!g_n && !n)
        return;
    w_cnt = g_n + n;
    run_job(J_WIPE);
    for (int y = 0; y < 200; y++) {
        w1[y] = (s16)(w1[y] + g_n * ff1a[y]);
        w2[y] = (s16)(w2[y] + g_n * ff2a[y]);
    }
    g_n = n;
    flip();
}

int lens_frame(u32 s)
{
    if (flip_pending) {
        video_flip_wait();
        flip_pending = 0;
        bb ^= 1;
    }
    if (pal_pending) {                      /* with the drawing just shown */
        dac_upload_changed();
        prof_colours();
        pal_pending = 0;
    }
#ifdef PART_PROF
    u16 t0 = frt_read();
#endif
    switch (phase) {
    case P_START:                           /* :105 (see the top) */
        phase = demo_musplus() > -30 ? P1_WAIT : P1;
        frame = 0;
        steps_first = 1;
        return 0;
    case P1_WAIT:
        if (!demo_musplus_reached(&armed, -7))
            return 0;
        phase = P1;                         /* :106-107 waitb */
        frame = 0;
        steps_first = 1;
        return 0;
    case P1: {
        if (steps_first) {
            steps_first = 0;
            s = 0;
        }
        int n = 0;                          /* :110-131 */
        for (u32 k = 0; k < s; k++, frame++)
            if (frame < 80)
                n += 6;
        wipe(n);
        if (frame >= 300) {
            phase = P2_WAIT;
            armed = 0;
        }
        break;
    }
    case P2_WAIT:                           /* :380-381 */
        wipe(0);                            /* (none left after frame 80) */
        if (!demo_musplus_reached(&armed, -21))
            return 0;
        phase = P2;                         /* dis_waitb */
        uframe = frame = 0;
        steps_first = 1;
        return 0;
    case P2:
        if (steps_first) {
            steps_first = 0;
        } else {
            uframe += (int)s;               /* :176-179 */
            frame += s > 3 ? 3 : (int)s;
        }
        if (uframe >= 715) {
            phase = P2_END;
            return 0;
        }
        if (uframe < 96) {                  /* :142-147 */
            int a = (uframe - 32) / 2;
            fade2_req = a < 0 ? 0 : a;
        }
        if (lens_u[bb] != NO_LENS) {
            lj.old_u = lens_u[bb];
            run_job(J_RESTORE);
        }
        {
            int x = path1[frame * 2], y = path1[frame * 2 + 1];
            lj.u1 = (x - lensxs) + (s32)(y - lensys) * 320;
            lj.u2 = (x - lensxs) + (s32)(y + lensys - 1) * 320;
            run_job(J_LENS);
            lens_u[bb] = (x - lensxs) + (y - lensys) * 320;
        }
        flip();
        break;
    case P2_END:                            /* :180-183 */
        uframe += (int)s;
        if (uframe < 720)
            return 0;
        /* part3 :189-201: rotpic (:374-382, done here, after part 2 is
         * over the tables), rotpic90 over back; inittwk */
        rotpic = (u8 *)part_work + 65536;
        for (int y = 0; y < 256; y++) {
            int a = y * 10 / 11 - 36 / 2;
            if (a < 0 || a > 199)
                a = 0;
            for (int x = 0; x < 256; x++)
                rotpic[x + y * 256] = back[x + 32 + a * 320];
        }
        rotpic90 = back;
        for (int x = 0; x < 256; x++)
            for (int y = 0; y < 256; y++)
                rotpic90[x + y * 256] = rotpic[y + (255 - x) * 256];
        for (int i = 0; i < 768; i++)
            demo_dac[i] = 0;
        demo_dac_upload();
        prof_colours();
        rot_screen();
        bb = 0;
        phase = P3;
        frame = 0;
        steps_first = 1;
        armed = 0;
        return 0;
    case P3:
        if (steps_first) {
            steps_first = 0;
        } else {
            frame += (int)s;                /* :265-273 */
            if (frame > 2000 - 128) {
                int a = (frame - (2000 - 128)) / 2;
                fade_req = a > 63 ? 63 : a;
            }
            if (frame < 16)
                fade_req = 64 + frame;
        }
        if (frame >= 2000 || demo_musplus_reached(&armed, -4)) {
            for (int i = 0; i < 768; i++)   /* :274-275 */
                demo_dac[i] = 63;
            demo_dac_upload();
            pal_pending = 0;
            for (int k = 0; k < 2; k++) {   /* the usual line table again */
                video_std_lines();
                video_flip();
            }
            phase = P_DONE;
            return 1;
        }
        {
            const s16 *p = path2 + frame * 4;
            rotate(p[0], p[1], p[2], p[3]);
        }
        flip();
        break;
    default:
        return 1;
    }
#ifdef PART_PROF
    t_draw = (u16)(frt_read() - t0);
    if (t_draw > t_max)
        t_max = t_draw;
    {
        int sc = phase <= P2_WAIT ? 0 : phase <= P2_END ? 1
               : frame > 2000 - 128 ? 3 : 2;
        if (t_draw > x_sc[sc])
            x_sc[sc] = t_draw;
        if (t_draw > 12000)
            n_over++;
    }
    if (want_flip) {
        char buf[40], *q = buf;
        q = text_str(q, "D"); q = text_udec(q, t_draw, 1);
        q = text_str(q, " X"); q = text_udec(q, t_max, 1);
        q = text_str(q, " F"); q = text_udec(q, SHARED->s_mix_late, 1);
        q = text_str(q, " U"); q = text_udec(q, SHARED->s_underruns, 1);
        text_draw(4, 2, buf);
        q = buf;
        q = text_str(q, "W"); q = text_udec(q, x_sc[0], 1);
        q = text_str(q, " L"); q = text_udec(q, x_sc[1], 1);
        q = text_str(q, " R"); q = text_udec(q, x_sc[2], 1);
        text_draw(4, 2 + TEXT_CH, buf);
        q = buf;
        q = text_str(q, "P"); q = text_udec(q, x_sc[3], 1);
        q = text_str(q, " O"); q = text_udec(q, n_over, 1);
        text_draw(4, 2 + 2 * TEXT_CH, buf);
    }
#endif
    if (want_flip) {
        video_flip_request();
        flip_pending = 1;
        want_flip = 0;
    }
    if (fade_req >= 0) {                    /* uploaded after the flip */
        pal_fade(fade_req);
        fade_req = -1;
    }
    if (fade2_req >= 0) {
        pal_fade2(fade2_req);
        fade2_req = -1;
    }
    return 0;
}
