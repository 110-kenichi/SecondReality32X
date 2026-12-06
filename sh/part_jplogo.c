/*
 * JPLOGO: the Ice Kingdom logo slides up, then bounces as a rubber sheet
 * with its rows zoomed by a sine. Original: reference/SecondReality/JPLOGO
 * (JP.C + ASM.ASM + ZOOM.INC = JPLOGO.EXE, MAKEFILE). C++ version:
 * Parts/JPLOGO/JP.cpp ("C++:").
 *
 * ---- The original ----
 *
 * Screen (ASM.ASM inittwk): 320x400 unchained, 80 bytes a line, all 64 KB
 * and the palette cleared; overscan colour 255 (JP.C:174-183, black).
 * JP.C main:
 *   :135-176  framey1 / framey2: 200 steps of the two edges (16ths of a
 *             line), then framey1t / framey2t: 800 frames, 4 a step,
 *             interpolated (only 0..511 are used)
 *   :186-200  palette (setpalarea(palette,0,256): ASM.ASM:118-139 sends
 *             count * 2 + first = 512 bytes, colours 0..169 and the red and
 *             green of 170, the rest stays 0); palette[64] = black; row[y]
 *             = picture columns 70..253, row[y][184] = 65; 0 -> 64
 *   :202-209  waitb, scrolly(400), waitb, every line zoomed at 184 into
 *             lines 0..399 (shown: lines 400..799, black)
 *   :210-219  a = 64, y = 400*64; while (y > 0) { y -= a; a += 6; y >= 0;
 *             scrolly(y / 64); waitb }  (the picture comes up, 83 frames)
 *   :221-222  waitb, doit
 * doit (:72-104): waits for dis_musplus() >= 4; then until frame >= 700:
 * frame += waitb() (the frames since the last waitb: DIS/DISINT.ASM:161-
 * 181 copperframecount, so the first one also counts the frames of the
 * music wait; C++: demo_vsync() the same, main.cpp:144-170); up to frame
 * 511 y1 = framey1t[frame] / 16, y2 = framey2t[frame] / 16 (later the last
 * values stay); xsc = (400 - (y2 - y1)) / 8; each line y: outside y1..y2-1
 * blank (zoom routine 0), else b = (y - y1) * 400 / (y2 - y1), a = 184 +
 * (sin1024[b * 32 / 25] * xsc + 32) / 64, a &= ~1, row b zoomed to a
 * (only lines whose b or a changed are drawn: the same picture).
 * linezoom (ASM.ASM:146-167): a > 318 -> 318, zoomt[a / 2]: ZOOM.INC, a
 * generated routine for each even a of 140..244 (smaller: 140, larger:
 * 244; C++: 144 for the small ones; a is 164..224 here, measured on the
 * PC 2026-12-06). Every routine writes pixels 32..287 of the line: a + 1
 * row bytes (0..184, the last the 65) centred at 160 - a / 2, 0 around
 * (tools/make_data.py jp_zoom runs ZOOM.INC and keeps the pixel -> row
 * byte table; there is no simple formula for it).
 *
 * ---- Here ----
 *
 * 400 lines -> 200 as the other 400-line pictures: the rows are the
 * 2-line box filter of the picture (tools/make_data.py jp_picture);
 * display line oy is the original's line 2 oy: during the slide the
 * original's line start + 2 oy, i.e. filtered row (start >> 1) + oy, by
 * the line table; in doit row b >> 1 zoomed by the table of a. Lines
 * outside y1..y2-1 show the black line. A buffer's image line is drawn
 * again only when its row or zoom changed (as the original's lasty /
 * lasts). Pixels 0..31 and 288..319 stay 0, as in the original.
 * Units of 8 lines shared by the two SH2s (sh/split.h).
 *
 * Time: one 70 Hz frame a step (sh/demo.c 7 / 6 a VBlank). The time the
 * original takes to draw the 400 lines before the slide (CPU bound) is not
 * added. Music wait ("reached or passed", AGENTS.md): musplus is >= 4
 * from row 4 of the pattern on for many rows, so the plain test is used
 * (as PLZPART's >= 13). Started as the first part (START_PART 14) the
 * C++ version skips this wait (JP.cpp doit, isDemoFirstPart); here too.
 */
#include "hw.h"
#include "demo.h"
#include "video.h"
#include "work.h"
#include "job.h"
#include "split.h"
#include "shared.h"
#include "parts.h"
#ifdef PART_PROF
#include "frt.h"
#include "text.h"
#endif

#define DATA_JPPIC     40       /* palette 768 (0..63) + 200 rows x 186 */
#define DATA_JPZOOM    41       /* 160 routine numbers + 54 x 256 */
#define DATA_JPSIN     42       /* JPLOGO/SIN1024.INC, s16 */

#define ROW_B          186      /* row bytes: 184 picture, 65, 0 */
#define ROWS           200
#define ZOOM_X         32       /* the routines write pixels 32..287 */
#define ZOOM_W         256
#define NROUT          54
#define UNIT_ROWS      8
#define UNITS          (ROWS / UNIT_ROWS)
#define KEY_NONE       0xFFFF

/* part_work (SDRAM is full otherwise): the rows, the routines' tables
 * (cached reads), sinb[0..399], framey1t /
 * framey2t [0..511], framey1 / framey2, the frame's job (jj), the
 * buffers' keys, the line table's lines */
#define ROWS_OFF       0
#define MAPS_OFF       37216    /* 200 * 186 = 37200, 16-byte aligned */
#define SIN_OFF        (MAPS_OFF + NROUT * ZOOM_W * 2 + 16)   /* (u16; the
                                   asm reads one entry after a routine) */
#define FY1T_OFF       (SIN_OFF + 1024)
#define FY2T_OFF       (FY1T_OFF + 1024)
#define FY1_OFF        (FY2T_OFF + 1024)
#define FY2_OFF        (FY1_OFF + 404)
#define JJ_OFF         ((FY2_OFF + 404 + 15) & ~15)
#define KEY_OFF        (JJ_OFF + 4 * ROWS)
#define LINES_OFF      (KEY_OFF + 2 * 2 * ROWS)
#define ZT_OFF         (LINES_OFF + ROWS)
#define G0_OFF         (ZT_OFF + 160)
#define G1_OFF         (G0_OFF + NROUT)

static const u8 *rows;
static const u16 *maps;                 /* u16: no extu in the asm */
static s16 *sinb, *fy1t, *fy2t;        /* sinb[b] = sin1024[b * 32 / 25] */
static u8 *zt;                          /* zoomt: routine of a / 2 */

/* the frame's job, read by the slave too (written before split_post) */
struct jp_job {
    u8 r[ROWS];                         /* the row a line shows (b >> 1) */
    u8 k[ROWS];                         /* its routine */
    u8 draw[ROWS];                      /* 1: draw it into this buffer */
    u8 pk[ROWS];                        /* the routine the buffer's line had */
};
static struct jp_job *jjp;
#define jj (*jjp)
/* the groups of 4 longs (16 pixels from pixel 32) a routine writes
 * other than 0: g0..g1-1 (the rest of a line is 0) */
static u8 *g0, *g1;
static u16 (*key)[ROWS];                /* a buffer's line: r << 8 | k */

enum { P_PRE, P_SLIDE, P_POST, P_MUS, P_RUN, P_DONE };
static int phase, pre, slide_y, slide_a, frame, y1, y2;
static int flip_pending, bb;

#ifdef PART_PROF
static u16 t_draw, t_max, n_over, n_rows, t_l, t_w, t_s, n_mu;
#define TEXT_Y  203                     /* text lines after the black line */
#endif

/* the long i of a zoomed line (the C version of sh/jp_line.S) */
static inline u32 zoom_long(const u8 *src, const u16 *m, int i)
{
    m += 4 * i;
    return (u32)src[m[0]] << 24 | (u32)src[m[1]] << 16 |
           (u32)src[m[2]] << 8 | src[m[3]];
}

void jp_line_asm(volatile u32 *d, const u8 *src, const u16 *map, u32 groups);

#ifdef JP_SELFTEST
static u32 st_bad, st_lines;            /* cache-through (both CPUs) */
#define ST_BAD   (*(volatile u32 *)((u32)&st_bad | 0x20000000))
#define ST_LINES (*(volatile u32 *)((u32)&st_lines | 0x20000000))
#endif

/* one image line: pixels 32..287 of row r through routine k (32-bit
 * writes to the frame buffer) */
static RAMCODE void line_draw(u32 oy)
{
    const u8 *src = rows + jj.r[oy] * ROW_B;
    u32 k = jj.k[oy], pk = jj.pk[oy], n0 = g0[k], n1 = g1[k];
    const u16 *m = maps + k * ZOOM_W;
    volatile u32 *d = (volatile u32 *)(IMG_LINE(oy) + ZOOM_X);
    /* the longs the last routine of this line wrote and this one does not
     * write: 0 (the others are 0 already) */
    for (u32 i = 4 * g0[pk]; i < 4 * n0; i++)
        d[i] = 0;
    for (u32 i = 4 * n1; i < 4 * (u32)g1[pk]; i++)
        d[i] = 0;
#if defined(__sh__) || defined(__SH2__)
    if (n1 > n0)                        /* (always, for a = 140..244) */
        jp_line_asm(d + 4 * n0, src, m + 16 * n0, n1 - n0);
#ifdef JP_SELFTEST
    u32 bad = 0;
    for (int i = 0; i < ZOOM_W / 4; i++)
        if (d[i] != zoom_long(src, m, i))
            bad = 1;
    ST_LINES = ST_LINES + 1;
    if (bad)
        ST_BAD = ST_BAD + 1;
#endif
#else
    for (int i = 0; i < ZOOM_W / 4; i++)
        d[i] = zoom_long(src, m, i);
#endif
}

static RAMCODE void unit(u32 u)
{
    for (u32 oy = u * UNIT_ROWS; oy < (u + 1) * UNIT_ROWS; oy++)
        if (jj.draw[oy])
            line_draw(oy);
}

RAMCODE void jplogo_slave(u32 kind, u32 a, const void *b, u32 seq)
{
    (void)kind; (void)a; (void)b;
    u32 tag = SPLIT_SLAVE_TAG(seq);
    cache_purge();
    SPLIT(1, tag, UNITS, unit(u), );
}

/* the lines marked in jj.draw, by both SH2s */
static void draw_marked(void)
{
    split_post(JOB_JPLOGO, 0, 0, UNITS);
#ifdef PART_PROF
    n_mu = 0;
    u32 w = SPLIT(0, 0, UNITS, { unit(u); n_mu++; }, );
    SPLIT_REST(w, UNITS, { unit(u); n_mu++; });
#else
    u32 w = SPLIT(0, 0, UNITS, unit(u), );
    SPLIT_REST(w, UNITS, unit(u));
#endif
}

/* the back buffer's line table: display line IMG_TOP + oy shows image line
 * img[oy] (>= ROWS: the black line) */
static void set_lines(const u8 *img)
{
    volatile u16 *lt = MARS_FRAMEBUFFER;
    for (int i = 0; i < 256; i++) {
        int y = i - IMG_TOP;
        u32 byte = (y >= 0 && y < IMG_H && img[y] < ROWS)
                   ? IMG_BYTE + (u32)img[y] * IMG_W : BLACK_BYTE;
        lt[i] = (u16)(byte >> 1);
    }
#ifdef PART_PROF
    for (int i = 0; i < 3 * TEXT_CH; i++)
        lt[IMG_TOP + 2 + i] = (u16)((IMG_BYTE + (u32)(TEXT_Y + i) * IMG_W) >> 1);
#endif
}

static u8 *lines;                       /* image line of display line oy */

/* JP.C:135-176 */
static void make_tables(void)
{
    s16 *fy1 = (s16 *)((u8 *)part_work + FY1_OFF);
    s16 *fy2 = (s16 *)((u8 *)part_work + FY2_OFF);
    int ya = 0, yb = 399 * 16, y1a = 500, y2a = 500, mika = 1, halt = 0;
    int a = 200, la;                    /* a: 200 after JP.C:130-131 */
    for (int f = 0; f < 200; f++) {
        if (!halt) {
            ya += y1a;
            yb += y2a;
            y2a += 16;
            if (yb > 400 * 16) {
                yb -= y2a;
                y2a = -y2a * mika / 8;
                if (mika < 4)
                    mika += 3;
            }
            y1a += 16;
            la = a;
            a = (yb - ya) - 400 * 16;
            if ((a & 0x8000) ^ (la & 0x8000))
                y1a = y1a * 7 / 8;
            y1a += a / 8;
            y2a -= a / 8;
        }
        if (f > 90) {
            if (yb >= 399 * 16) {
                yb = 400 * 16;
                halt = 1;
            } else {
                y2a = 8;
            }
            ya = yb - 400 * 16;
        }
        fy1[f] = (s16)ya;
        fy2[f] = (s16)yb;
    }
    /* (16-bit ints in the original: no value here leaves 16 bits, checked
     * on the PC 2026-12-06) */
    for (int i = 0; i < 512; i++) {
        int b = i / 4, c = i & 3, d = 3 - c;
        fy1t[i] = (s16)((fy1[b] * d + fy1[b + 1] * c) / 3);
        fy2t[i] = (s16)((fy2[b] * d + fy2[b + 1] * c) / 3);
    }
}

void jplogo_init(void)
{
    const u8 *pic = demo_data(DATA_JPPIC, 0);
    {
        u32 *w = part_work;             /* rows: 32-bit copies from ROM */
        const u32 *s = (const u32 *)(pic + 768);
        for (int i = 0; i < ROWS * ROW_B / 4; i++)
            w[ROWS_OFF / 4 + i] = s[i];
        const u8 *z = demo_data(DATA_JPZOOM, 0);
        zt = (u8 *)part_work + ZT_OFF;
        g0 = (u8 *)part_work + G0_OFF;
        g1 = (u8 *)part_work + G1_OFF;
        for (int i = 0; i < 160; i++)
            zt[i] = z[i];
        u16 *m = (u16 *)((u8 *)part_work + MAPS_OFF);
        for (int i = 0; i < NROUT * ZOOM_W; i++)
            m[i] = z[160 + i];
        m[NROUT * ZOOM_W] = 0;
        for (int r = 0; r < NROUT; r++) {
            int f = ZOOM_W, l = -1;
            for (int i = 0; i < ZOOM_W; i++)
                if (m[r * ZOOM_W + i] != ROW_B - 1) {
                    if (f == ZOOM_W)
                        f = i;
                    l = i;
                }
            g0[r] = (u8)(f / 16);
            g1[r] = (u8)((l + 16) / 16);
        }
        const s16 *sn = (const s16 *)demo_data(DATA_JPSIN, 0);
        sinb = (s16 *)((u8 *)part_work + SIN_OFF);
        for (int b = 0; b < 400; b++)  /* JP.C:93 */
            sinb[b] = sn[b * 32 / 25];
    }
    rows = (const u8 *)part_work + ROWS_OFF;
    jjp = (struct jp_job *)((u8 *)part_work + JJ_OFF);
    key = (u16 (*)[ROWS])((u8 *)part_work + KEY_OFF);
    lines = (u8 *)part_work + LINES_OFF;
    maps = (const u16 *)((u8 *)part_work + MAPS_OFF);
    fy1t = (s16 *)((u8 *)part_work + FY1T_OFF);
    fy2t = (s16 *)((u8 *)part_work + FY2T_OFF);
    make_tables();

    /* inittwk: palette 0; JP.C:194-197 setpalarea 512 bytes (see the top) */
    for (int i = 0; i < 768; i++)
        demo_dac[i] = i < 512 ? pic[i] : 0;
    demo_dac[64 * 3] = demo_dac[64 * 3 + 1] = demo_dac[64 * 3 + 2] = 0;
    /* both buffers: the picture zoomed at 184 in lines 0..199, shown
     * nowhere yet (scrolly(400)) */
    for (int i = 0; i < ROWS; i++) {
        jj.r[i] = (u8)i;
        jj.k[i] = zt[184 / 2];
        jj.draw[i] = 1;
        jj.pk[i] = jj.k[i];             /* (the buffers are 0) */
        lines[i] = ROWS;
    }
    for (int i = 0; i < 2; i++) {
        video_fill(0);
        video_set_border(0);
        draw_marked();
        set_lines(lines);
        video_flip();
        for (int j = 0; j < ROWS; j++)
            key[i][j] = (u16)(jj.r[j] << 8 | jj.k[j]);
    }
    bb = 0;
    demo_dac_upload();
#ifdef PART_PROF
    {
        static const u16 tp[2] = { COLOR(31, 0, 0), COLOR(0, 0, 8) };
        video_set_palette(tp, PAL_TEXT_FG, 2);
    }
    t_max = n_over = 0;
#endif
    phase = P_PRE;
    pre = 0;
    slide_y = 400 * 64;
    slide_a = 64;
    frame = 0;
    flip_pending = 0;
}

/* doit's lines for this frame (y1, y2): what each line shows, and which
 * of this buffer's lines to draw */
static void doit_lines(void)
{
    int den = y2 - y1, xsc = (400 - den) / 8;
    int oy = y1 > 0 ? (y1 + 1) >> 1 : 0;        /* first 2 oy >= y1 */
    int oe = (y2 + 1) >> 1;                     /* first 2 oy >= y2 */
    if (oe > ROWS)
        oe = ROWS;
    u8 *ln = lines, *dr = jj.draw, *rr = jj.r, *kk = jj.k, *pk = jj.pk;
    u16 *kb = key[bb];
    const s16 *sb = sinb;
    for (int i = 0; i < oy; i++) {
        ln[i] = ROWS;
        dr[i] = 0;
    }
    for (int i = oe; i < ROWS; i++) {
        ln[i] = ROWS;
        dr[i] = 0;
    }
    /* b = (2 oy - y1) * 400 / den, stepping 800 a line (exact) */
    s32 num = (2 * oy - y1) * 400;
    s32 q = hw_div(num, den), rem = num - q * den;
    s32 qs = hw_div(800, den), rs = 800 - qs * den;
    for (; oy < oe; oy++) {
        s32 a = 184 + (sb[q] * xsc + 32) / 64;
        a &= ~1;
        if ((u32)a > 318)                       /* ASM.ASM:157-159 */
            a = 318;
        u32 k = zt[a >> 1];
        u32 kv = (u32)(q >> 1) << 8 | k;
        u32 old = kb[oy];
        ln[oy] = (u8)oy;
        if (old != kv) {
            rr[oy] = (u8)(q >> 1);
            kk[oy] = (u8)k;
            pk[oy] = (u8)old;
            kb[oy] = (u16)kv;
            dr[oy] = 1;
#ifdef PART_PROF
            n_rows++;
#endif
        } else {
            dr[oy] = 0;
        }
        q += qs;
        rem += rs;
        if (rem >= den) {
            rem -= den;
            q++;
        }
    }
}

int jplogo_frame(u32 s)
{
    if (flip_pending) {
        video_flip_wait();
        flip_pending = 0;
        bb ^= 1;
    }
    if (phase == P_DONE)
        return 1;
    for (u32 i = 0; i < s; i++) {
        switch (phase) {
        case P_PRE:                     /* JP.C:202-205 two waitb */
            if (++pre == 2)
                phase = P_SLIDE;
            break;
        case P_SLIDE:                   /* :214-219 one step, its waitb */
            slide_y -= slide_a;
            slide_a += 6;
            if (slide_y < 0)
                slide_y = 0;
            if (slide_y == 0)
                phase = P_POST;
            break;
        case P_POST:                    /* :221 waitb */
            phase = P_MUS;
            break;
        default:                        /* doit: frames since that waitb */
            frame++;
        }
    }
    /* :77; the first waitb after it returns at least 1 */
    if (phase == P_MUS && (demo_first || demo_musplus() >= 4) && frame > 0)
        phase = P_RUN;
#ifdef PART_PROF
    u16 t0 = frt_read();
    n_rows = 0;
#endif
    if (phase != P_RUN) {               /* scrolly(slide_y / 64) */
        int st = slide_y / 64;
        for (int oy = 0; oy < ROWS; oy++)
            lines[oy] = (u8)(st + 2 * oy < 400 ? (st >> 1) + oy : ROWS);
        set_lines(lines);
    } else {
        if (frame <= 511) {             /* :82-87 */
            y1 = fy1t[frame] / 16;
            y2 = fy2t[frame] / 16;
        }
#ifdef PART_PROF
        u16 t1 = frt_read();
        doit_lines();
        u16 t2 = frt_read();
        draw_marked();
        u16 t3 = frt_read();
        set_lines(lines);
        t_l = (u16)(t2 - t1);
        t_w = (u16)(t3 - t2);
        t_s = (u16)(frt_read() - t3);
#else
        doit_lines();
        draw_marked();
        set_lines(lines);
#endif
    }
#ifdef PART_PROF
    t_draw = (u16)(frt_read() - t0);
    if (t_draw > t_max)
        t_max = t_draw;
    if (t_draw > 12000)
        n_over++;
    {
        for (int y = TEXT_Y; y < TEXT_Y + 3 * TEXT_CH; y++) {
            volatile u32 *d = (volatile u32 *)IMG_LINE(y);
            for (int i = 0; i < IMG_W / 4; i++)
                d[i] = 0;
        }
        char buf[40], *q = buf;
        q = text_str(q, "A"); q = text_udec(q, t_draw, 1);
        q = text_str(q, " X"); q = text_udec(q, t_max, 1);
        q = text_str(q, " F"); q = text_udec(q, SHARED->s_mix_late, 1);
        q = text_str(q, " U"); q = text_udec(q, SHARED->s_underruns, 1);
        text_draw(4, TEXT_Y, buf);
        q = buf;
        q = text_str(q, "O"); q = text_udec(q, n_over, 1);
        q = text_str(q, " L"); q = text_udec(q, n_rows, 1);
        q = text_str(q, " T"); q = text_udec(q, (u32)frame, 1);
        q = text_str(q, " M"); q = text_udec(q, (u32)(demo_musplus() + 32), 1);
#ifdef JP_SELFTEST
        q = text_str(q, " S"); q = text_udec(q, ST_BAD, 1);
        q = text_str(q, " "); q = text_udec(q, ST_LINES, 1);
#endif
        text_draw(4, TEXT_Y + TEXT_CH, buf);
        q = buf;
        q = text_str(q, "D"); q = text_udec(q, t_l, 1);
        q = text_str(q, " W"); q = text_udec(q, t_w, 1);
        q = text_str(q, " S"); q = text_udec(q, t_s, 1);
        q = text_str(q, " K"); q = text_udec(q, n_mu, 1);
        text_draw(4, TEXT_Y + 2 * TEXT_CH, buf);
    }
#endif
    video_flip_request();
    flip_pending = 1;
    if (phase == P_RUN && frame >= 700) {      /* :78 */
        phase = P_DONE;
        video_flip_wait();
        flip_pending = 0;
        return 1;
    }
    return 0;
}
