/*
 * GLENZ: the title squeezed away, the floor bouncing in, and the two
 * see-through ("glenz") objects.
 * Original: reference/SecondReality/GLENZ (GLENZ.EXE, MAKEFILE: MAIN.C,
 * ZOOMER.C, VEC.ASM, MATH.ASM, NEW.ASM in VIDPOLY.ASM, VID.ASM). C++
 * version: Parts/GLENZ/GLENZ_MAIN.cpp ("C++:"; differences noted below).
 *
 * ---- The original, step by step ----
 *
 * MAIN.C:294-296  wait while dis_musplus() < -19, dis_setmframe(0).
 * ZOOMER.C:20-74 zoomer2(), on BEGLOGO's 320x400 picture, one step per
 *            dis_waitb: zya++, zy += zya / 4 (at most 260); lines zly..zy
 *            and 399-zy2..399 (zy2 = 125 zy / 260) to colour 255 (black,
 *            BEG.C:25-33); colours 0..127 = (pal1 (32 - c) + 30 c) >> 5,
 *            c = step (at most 32), setpalarea after the waitb. 47 steps
 *            (zy reaches 260), then colour 0 black and the screen cleared.
 * MAIN.C:298-312  mode 13h, DAC black, colours 0..15 = FC.UH's palette.
 * MAIN.C:316-352  the floor bounces in: per waitb (70 Hz) ya++, yy += ya;
 *            past 768 back and ya = -ya 2/3, until |ya| < 4 (177 frames
 *            drawn); rows y1-4..y1-1 black, y1..y2-1 floor rows c / 256
 *            (c += 25600 / (y2 - y1)), then 8 rows of the floor's edge
 *            (FC rows 100..107) and 8 black.
 * MAIN.C:354-404  at mframe 300: DAC = tmppal (colour a < 16: backpal[a],
 *            else backpal[a & 7] + 16 grey if a & 8), lightshift 9, ypos
 *            -9000; bgpic = the screen; at mframe 333 pal = backpal; the
 *            copper (dis_setcopper) writes pal (colours 0..15) each VBlank.
 * MAIN.C:405-640  until frame 7000 or dis_musplus() in -15..-1:
 *            repeat = dis_waitb(); repeat x the step (:418-583: rotation,
 *            the bounce of the small object, the big object from frame
 *            800, the fades, rows 150.. of the floor wiped at 765..789);
 *            then the objects are drawn once (:586-638).
 * Drawing (VEC.ASM, NEW.ASM): the points are rotated (MATH.ASM calcmatrix
 *            rY rX rZ with sintable16 in 0.1 degrees), scaled, projected
 *            (VID.ASM init320x200: x 256 X / Z + 160, y 213 Y / Z + 130, Z
 *            at least 128). Each face's colour is XORed into the pixels
 *            right of its edges (NEW.ASM pass2: per row, the edges sorted
 *            by x give a list of (position, colour) changes); pass3
 *            compares this list with the last frame's and writes colour |
 *            bgpic only where the XOR of the colours changed.
 *            The small object (demo_glz): a face facing away is colour 0
 *            or 4 (bit 1 of its number); a face facing the viewer gets a
 *            slot (2, 4, .. 30, kept while it faces the viewer) and colour
 *            slot * 8; DAC colours slot * 8 .. + 15 are set to its light
 *            (the face's area / 128, or / 256 + / 512 with lightshift 10,
 *            at most 63) + backpal / 4: grey, or blue (B light, G light / 2,
 *            R 7 or 10) for every other face. The big object (demo_glz2):
 *            facing colour 0 or 1, away 4 or 2.
 *
 * ---- Here ----
 *
 * The 320x400 title (BEGLOGO) is shown at 200 lines (row r = lines 2r,
 * 2r+1, tools/make_data.py): a row turns black when either of its lines
 * is in a band (top rows 0..zy/2, bottom rows from (399 - zy2) / 2).
 * The rest of GLENZ is 320x200 as the original.
 *
 * The original draws into its one page as the frame goes. Here the page
 * is kept in SDRAM (vram, 64000 bytes) and pass3 writes it exactly as
 * the original; the rows' changed parts of this frame and the last one
 * are copied to the back buffer (which shows the page as it was two
 * frames ago), then the buffers swap. bgpic is the floor: each row is a
 * row of FC.UH or black (rowsrc), as the bounce leaves them.
 * The palette (demo_dac: colours 0..15 = pal as the copper writes them,
 * the slot colours as demo_glz writes them) is set at the swap.
 *
 * int is 16 bits in the original (Microsoft C, MAKEFILE /AL): the
 * bounce's -yposa * boingm overflows at frame 667 (-40160, as 16 bits
 * 25376), so the object does not fly up then but sinks on through the
 * floor level for 3 frames. The C++ version computes in 32 bits there
 * (C++:1428); here 16 bits as the original. The PC model of the original
 * (16-bit ints, the ASM register by register) gives: no edge starts
 * below row 255 (NEW.ASM would write past nep), never more than 13
 * visible faces (no 16th slot), at most 3144 changes in a list (pages
 * of 4096 here), at most 34 edges on a row, 73 edges.
 * C++ version differences not taken: the blue faces' red is 0 there
 * (C++:223), 7 / 10 in VEC.ASM:439,472-480; the slot search falls back
 * to slot 2 there (C++:208), to 32 (colour 0) in VEC.ASM:454-462.
 *
 * Time: one step per 70 Hz frame (sh/demo.c: 7 / 6 a VBlank). mframe is
 * the music's tick count (DIS/DISINT.ASM, md/player.c np_zframe). The
 * music waits are "reached or passed" (demo_musplus_reached).
 */
#include "demo.h"
#include "video.h"
#include "work.h"
#include "shared.h"
#ifdef PART_PROF
#include "frt.h"
#include "text.h"
#endif

#define DATA_TECHSIN   47       /* SIN1024.INC (GLENZ's is the same bytes) */
#define DATA_GLENZFC   49       /* FC.UH: 16 header + 768 palette + 320x200 */
#define DATA_GLENZSIN  50       /* MATHSIN.INC: sintable16 900 + costable16 */
#define FC_PAL         16
#define FC_PIX         784

#define PAGE_EV        4096     /* events a list (3144 at most, see above) */
#define MAX_EDGES      128      /* 73 at most */

enum { P_WAITMUS, P_ZOOM, P_BOUNCE, P_WAIT300, P_WAIT333, P_MAIN, P_END };

/* faces of one object (ceasypolylist), edges (NEW.ASM ne) */
typedef struct { s16 n; u8 col; s16 v[6]; } face_t;
typedef struct { s32 x, dx; s16 y2; u8 col, next; } edge_t;

/* in the work area (sh/work.h; 103 KB) */
typedef struct {
    u8 vram[64000];             /* the original's page */
    u32 page[2][PAGE_EV];       /* change lists: pos << 16 | colour */
    edge_t ne[MAX_EDGES];
    s16 dmin[2][200], dmax[2][200];     /* changed x range: this / last */
    const u8 *rowsrc[200];      /* the page's floor rows: FC rows or 0 */
    const u8 *bg[200];          /* bgpic: the same */
#ifdef GLENZ_CMP
    const u8 *bgrom[200];       /* bgpic rows in FC.UH (ROM), as before */
#endif
    face_t faces[24];
    u8 rolcol[256], rolused[256];       /* VEC.ASM:396-397 */
    u8 nep[200];                /* first edge starting on a row */
    u8 nl[MAX_EDGES];           /* active edges */
    u8 pal1[384];               /* ZOOMER.C pal1, colours 0..127 */
    u8 bgrow[200 - 126][320];   /* bgpic's floor rows (126.., see
                                 * floor_draw) copied out of the ROM:
                                 * pass3 reads them for every byte it
                                 * writes (2026-12-08 hardware p3prof: B
                                 * 10194 FRT for 3500 bytes) */
} gz_work;
typedef char gz_work_fits[sizeof(gz_work) <= PART_WORK_BYTES ? 1 : -1];
#define W ((gz_work *)part_work)
#define VRAM (W->vram)
#define PAGE(i) (W->page[i])

static int phase, armed, flip_pending, pal_pending, bk;
static u32 t0;                  /* dis_setmframe(0): the tick count */
static const u8 *fc;
static const s16 *sinc, *sin1024;


/* ---------------- zoomer2 (ZOOMER.C:20-74) ---------------- */

static int zy, zya, zy2, zframe;
static int ztop[2], zbot[2];    /* per buffer: rows 0..ztop-1, zbot..199 black */

static int zoom_step(void)      /* one pass of :37-63; 1 when the loop ends */
{
    if (zy == 260)
        return 1;
    zya++;
    zy += zya / 4;
    if (zy > 260) zy = 260;
    zy2 = 125 * zy / 260;
    int c = zframe, b;
    if (c > 32) c = 32;
    b = 32 - c;
    for (int a = 0; a < 128 * 3; a++)
        demo_dac[a] = (u8)((W->pal1[a] * b + 30 * c) >> 5);
    zframe++;
    return 0;
}

static void fill_rows(int from, int to, u32 w)      /* rows from..to-1 */
{
    for (int y = from; y < to; y++) {
        volatile u32 *d = (volatile u32 *)IMG_LINE(y);
        for (int i = 0; i < IMG_W / 4; i++)
            d[i] = w;
    }
}

static void zoom_draw(void)
{
    int top = (zy >> 1) + 1, bot = (399 - zy2) >> 1;
    if (top > ztop[bk]) {
        fill_rows(ztop[bk], top, 0xFFFFFFFF);
        ztop[bk] = top;
    }
    if (bot < zbot[bk]) {
        fill_rows(bot, zbot[bk], 0xFFFFFFFF);
        zbot[bk] = bot;
    }
}

/* ---------------- the floor (MAIN.C:298-352) ---------------- */

static int yy, ya, bb;
static int clears, redraw;      /* buffers still to clear / to get the floor */

static int bounce_step(void)    /* one pass of :318-351; 1 at the break */
{
    int y, y1, y2, c, ry;
    ya++;
    yy += ya;
    if (yy > 48 * 16) {
        yy -= ya;
        ya = -ya * 2 / 3;
        if (ya > -4 && ya < 4)
            return 1;
    }
    y = yy / 16;
    y1 = 130 + y / 2;
    y2 = 130 + y * 3 / 2;
    if (y2 != y1) bb = 25600 / (y2 - y1);
    for (ry = y1 - 4; ry < y1; ry++)
        if (ry <= 199) W->rowsrc[ry] = 0;
    for (c = 0; ry < y2; ry++, c += bb)
        if (ry <= 199) W->rowsrc[ry] = fc + FC_PIX + (c / 256) * 320;
    for (c = 0; c < 16; c++, ry++)
        if (ry <= 199) W->rowsrc[ry] = c > 7 ? 0 : fc + FC_PIX + (100 + c) * 320;
    return 0;
}

static void floor_draw(void)    /* rows 126.. (y1 - 4 >= 126); above: 0 */
{
    for (int y = 126; y < 200; y++) {
        volatile u32 *d = (volatile u32 *)IMG_LINE(y);
        const u32 *s = (const u32 *)W->rowsrc[y];
        if (s)
            for (int i = 0; i < IMG_W / 4; i++) d[i] = s[i];
        else
            for (int i = 0; i < IMG_W / 4; i++) d[i] = 0;
    }
}

/* ---------------- the main loop's state (MAIN.C:405-583) ---------------- */

static u8 backpal[48], pal[48], lightshift;
static int frame, rx, ry, rz, ypos, yposa, boingm, boingd;
static int jello, jelloa, xscale, yscale, zscale, bscale;
static int oxp, oyp, ozp, oxb, oyb, ozb;
static int cur;                 /* PAGE(cur) is the list being made */
static int dcur;

static void main_start(void)    /* MAIN.C:354-379 */
{
    for (int a = 0; a < 48; a++) backpal[a] = fc[FC_PAL + a];
    for (int a = 0; a < 256; a++) {
        int b = a < 16 ? a : a & 7;
        int r = backpal[b * 3], g = backpal[b * 3 + 1];
        b = backpal[b * 3 + 2];
        if ((a & 8) && a > 15) { r += 16; g += 16; b += 16; }
        demo_dac[a * 3] = (u8)(r > 63 ? 63 : r);
        demo_dac[a * 3 + 1] = (u8)(g > 63 ? 63 : g);
        demo_dac[a * 3 + 2] = (u8)(b > 63 ? 63 : b);
    }
    lightshift = 9;
    rx = ry = rz = 0;
    ypos = -9000; yposa = 0;
    boingm = 6; boingd = 7;
    jello = jelloa = 0;
    xscale = yscale = zscale = 120; bscale = 0;
    oxp = oyp = ozp = oxb = oyb = ozb = 0;
    frame = 0;
    for (int y = 0; y < 200; y++) {     /* :382 bgpic = vram */
        const u32 *s = (const u32 *)W->rowsrc[y];
        W->bg[y] = 0;
#ifdef GLENZ_CMP
        W->bgrom[y] = (const u8 *)s;
#endif
        if (s && y >= 126) {            /* (none above: floor_draw) */
            u32 *b = (u32 *)W->bgrow[y - 126];
            for (int i = 0; i < 80; i++) b[i] = s[i];
            W->bg[y] = W->bgrow[y - 126];
        }
        u32 *d = (u32 *)(VRAM + y * 320);
        for (int i = 0; i < 80; i++) d[i] = s ? s[i] : 0;
        W->dmin[0][y] = W->dmin[1][y] = 320;
        W->dmax[0][y] = W->dmax[1][y] = -1;
    }
    for (int i = 0; i < 256; i++) W->rolcol[i] = W->rolused[i] = 0;
    PAGE(0)[0] = PAGE(1)[0] = 0xFFFF0000;   /* NEW.ASM:39-44 the -1 seed */
    cur = 0;
}

static void main_step(void)     /* one pass of MAIN.C:418-583 */
{
    int a, b, y, r, g;
    frame++;
    rx += 32; ry += 7;
    rx %= 3 * 3600; ry %= 3 * 3600; rz %= 3 * 3600;
    if (frame > 900) {
        a = frame - 900;
        b = frame - 900; if (b > 50) b = 50;
        oxp = sin1024[(a * 3) & 1023] * b / 10;
        oyp = sin1024[(a * 5) & 1023] * b / 10;
        ozp = (sin1024[(a * 4) & 1023] / 2 + 128) * b / 16;
        if (frame > 1800) {
            a = frame - 1800 + 64; if (a > 1024) a = 1024;
            oxb = -sin1024[(a * 6) & 1023] * a / 40;
            oyb = -sin1024[(a * 7) & 1023] * a / 40;
            ozb = (sin1024[(a * 8) & 1023] + 128) * a / 40;
        } else {
            oxb = -sin1024[(a * 6) & 1023];
            oyb = -sin1024[(a * 7) & 1023];
            ozb = sin1024[(a * 8) & 1023] + 128;
        }
        b = 1800 - frame;
        if (b < 0) {
            if (b < -99) b = -99;
            oyp -= b * b / 2;
        }
    }
    if (frame > 800) {
        if (frame > 1220 + 789) {
            if (xscale > 0) xscale--;
            if (yscale > 0) yscale--;
            if (zscale > 0) zscale--;
            if (bscale > 0) bscale--;
        } else if (frame > 1400 + 789) {   /* never reached (as written) */
            if (bscale > 0) bscale -= 8;
            if (bscale < 0) bscale = 0;
        } else {
            if (bscale < 180) bscale += 2;
            else bscale = 180;
        }
        if (bscale > xscale) lightshift = 10;
    } else {
        if (frame < 640 + 70) {
            yposa += 31;
            ypos += yposa / 40;
            if (ypos > -300) {
                ypos -= yposa / 40;
                yposa = (s16)(-yposa * boingm) / boingd;    /* 16-bit int */
                boingm += 2; boingd++;
            }
            if (ypos > -900 && yposa > 0) {
                jello = (s16)((ypos + 900) * 5) / 3;
                jelloa = 0;
            }
        } else {
            if (ypos > -2800) ypos -= 16;
            else if (ypos < -2800) ypos += 16;
        }
        yscale = xscale = 120 + jello / 30;
        zscale = 120 - jello / 30;
        a = jello;
        jello = (s16)(jello + jelloa);
        if ((a < 0 && jello > 0) || (a > 0 && jello < 0))
            jelloa = (s16)(jelloa * 5) / 6;
        a = jello / 20;
        jelloa = (s16)(jelloa - a);
    }
    if (frame > 1280 + 789) {
        b = 1280 + 789 + 64 - frame; if (b < 0) b = 0;
        for (a = 0; a < 48; a++) pal[a] = (u8)(backpal[a] * b / 64);
    } else if (frame > 700) {
        if (frame < 765) {
            b = 764 - frame; if (b < 0) b = 0;
            for (a = 0; a < 48; a++) pal[a] = (u8)(backpal[a] * b / 64);
        } else if (frame < 790) {
            y = 150 + (frame - 765) * 2;            /* rows y, y + 1 */
            for (int k = y; k < y + 2; k++) {
                W->bg[k] = 0;
#ifdef GLENZ_CMP
                W->bgrom[k] = 0;
#endif
                u32 *d = (u32 *)(VRAM + k * 320);
                for (int i = 0; i < 80; i++) d[i] = 0;
                W->dmin[dcur][k] = 0; W->dmax[dcur][k] = 319;
            }
            if (frame > 785) for (a = 0; a < 16; a++) {
                r = g = b = 0;
                if (a & 1) r += 10;
                if (a & 2) r += 30;
                if (a & 4) r += 20;
                if (a & 8) { r += 16; g += 16; b += 16; }
                if (r > 63) r = 63;
                if (g > 63) g = 63;
                if (b > 63) b = 63;
                backpal[a * 3] = (u8)r; backpal[a * 3 + 1] = (u8)g;
                backpal[a * 3 + 2] = (u8)b;
            }
        } else if (frame < 795) {
            for (a = 0; a < 48; a++) pal[a] = backpal[a];
        }
    }
}

/* ---------------- the objects (MATH.ASM, VEC.ASM) ---------------- */

#define ZZZ 50
#define QQQ 99
static const s16 points[14][3] = {         /* MAIN.C:88-102 */
    {-100*ZZZ,-100*ZZZ,-100*ZZZ}, {100*ZZZ,-100*ZZZ,-100*ZZZ},
    {100*ZZZ,100*ZZZ,-100*ZZZ}, {-100*ZZZ,100*ZZZ,-100*ZZZ},
    {-100*ZZZ,-100*ZZZ,100*ZZZ}, {100*ZZZ,-100*ZZZ,100*ZZZ},
    {100*ZZZ,100*ZZZ,100*ZZZ}, {-100*ZZZ,100*ZZZ,100*ZZZ},
    {0,0,-170*ZZZ}, {0,0,170*ZZZ}, {170*ZZZ,0,0}, {-170*ZZZ,0,0},
    {0,170*ZZZ,0}, {0,-170*ZZZ,0} };
static const s16 pointsb[14][3] = {        /* MAIN.C:163-177 */
    {-60*QQQ,-60*QQQ,-60*QQQ}, {60*QQQ,-60*QQQ,-60*QQQ},
    {60*QQQ,60*QQQ,-60*QQQ}, {-60*QQQ,60*QQQ,-60*QQQ},
    {-60*QQQ,-60*QQQ,60*QQQ}, {60*QQQ,-60*QQQ,60*QQQ},
    {60*QQQ,60*QQQ,60*QQQ}, {-60*QQQ,60*QQQ,60*QQQ},
    {0,0,-105*QQQ}, {0,0,105*QQQ}, {105*QQQ,0,0}, {-105*QQQ,0,0},
    {0,105*QQQ,0}, {0,-105*QQQ,0} };
/* faces: colour number, 3 points (MAIN.C:219-282 epolys / epolysb, all
 * triangles; the colour words' high byte 0x40 is not used) */
static const u8 epolys[24][4] = {
    {0x02,0,1,8}, {0x04,1,2,8}, {0x06,2,3,8}, {0x08,3,0,8},
    {0x0a,2,1,10}, {0x0c,1,5,10}, {0x0e,5,6,10}, {0x10,6,2,10},
    {0x12,2,6,12}, {0x14,6,7,12}, {0x16,7,3,12}, {0x18,3,2,12},
    {0x1a,0,3,11}, {0x1c,3,7,11}, {0x1e,7,4,11}, {0x20,4,0,11},
    {0x22,5,1,13}, {0x24,1,0,13}, {0x26,0,4,13}, {0x28,4,5,13},
    {0x2a,5,4,9}, {0x2c,4,7,9}, {0x2e,7,6,9}, {0x30,6,5,9} };
static const u8 epolysb[24][4] = {
    {0x04,0,1,8}, {0x02,1,2,8}, {0x04,2,3,8}, {0x02,3,0,8},
    {0x04,2,1,10}, {0x02,1,5,10}, {0x04,5,6,10}, {0x02,6,2,10},
    {0x04,2,6,12}, {0x02,6,7,12}, {0x04,7,3,12}, {0x02,3,2,12},
    {0x04,0,3,11}, {0x02,3,7,11}, {0x04,7,4,11}, {0x02,4,0,11},
    {0x04,5,1,13}, {0x02,1,0,13}, {0x04,0,4,13}, {0x02,4,5,13},
    {0x04,5,4,9}, {0x02,4,7,9}, {0x04,7,6,9}, {0x02,6,5,9} };

/* imul + shld dx,ax,1: bits 15..30 of the product */
static inline s16 m16(s16 a, s16 b) { return (s16)(((s32)a * b) >> 15); }

static int checkdeg(int r)      /* MATH.ASM:17-28 */
{
    while (r >= 3600) r -= 3600;
    while (r < 0) r += 3600;
    return r;
}

/* _cmatrix_yxz(rotx, roty, rotz) (MATH.ASM:31-44) puts roty where
 * calcmatrix (:46-159) reads its "X" angle and rotx its "Y" */
static void cmatrix_yxz(int rotx, int roty, int rotz, s16 *m)
{
    int ax = checkdeg(roty), ay = checkdeg(rotx), az = checkdeg(rotz);
    s16 xs = sinc[ax], xc = sinc[ax + 900];
    s16 ys = sinc[ay], yc = sinc[ay + 900];
    s16 zs = sinc[az], zc = sinc[az + 900];
    s16 d0, d2, d12, d14, cx, t;
    d14 = m16(ys, zs);                  /* 14a */
    d0 = m16(yc, zc);                   /* 0a */
    d14 = (s16)(d14 - m16(d0, xs));     /* 14b: Xsin (Ycos Zcos) */
    cx = m16(xs, ys);
    d0 = (s16)(d0 - m16(zs, cx));       /* 0b */
    d2 = m16(zc, cx);                   /* 2a */
    t = m16(yc, zs);
    d2 = (s16)(d2 + t);                 /* 2b */
    d12 = m16(xs, t);                   /* 12a: Xsin (Ycos Zsin) */
    d12 = (s16)(d12 + m16(ys, zc));     /* 12b */
    m[0] = d0; m[1] = d2; m[2] = (s16)-m16(xc, ys);
    m[3] = (s16)-m16(xc, zs); m[4] = m16(xc, zc); m[5] = xs;
    m[6] = d12; m[7] = d14; m[8] = m16(xc, yc);
}

/* rotlist (VEC.ASM:87-168): x = row 0, y = row 2, z = row 1, each the
 * 64-bit sum >> 15. The sums fit in 32 bits here (points <= 10395,
 * matrix <= 32767 or scale * 64 <= 11520 on the diagonal: < 2^31), so
 * 32-bit products give the same. */
static s16 sx[14], sy[14];
static void transform(const s16 (*p)[3], int rotx, int roty, int rotz,
                      int scx, int scy, int scz, s32 xa, s32 ya_, s32 za, int clip)
{
    s16 m[9];
    cmatrix_yxz(rotx, roty, rotz, m);
    for (int k = 0; k < 14; k++) {
        s32 x = p[k][0], y = p[k][1], z = p[k][2];
        s32 r0 = (m[0] * x + m[1] * y + m[2] * z) >> 15;
        s32 r1 = (m[3] * x + m[4] * y + m[5] * z) >> 15;
        s32 r2 = (m[6] * x + m[7] * y + m[8] * z) >> 15;
        /* the second rotlist, the scale matrix (MAIN.C:595-605): its
         * input is (r0, r2, r1); out x = m0 r0, z = m4 r2, y = m8 r1 */
        s32 X = ((s32)(s16)(scx * 64) * r0 >> 15) + xa;
        s32 Y = ((s32)(s16)(scz * 64) * r1 >> 15) + ya_;
        s32 Z = ((s32)(s16)(scy * 64) * r2 >> 15) + za;
        if (clip && Y >= 1500) Y = 1500;        /* cliplist :234-253 */
        /* projlist (:170-232): Z at least projminz 128 */
        s32 zz = Z < 128 ? 128 : Z;
        sy[k] = (s16)(hw_div(Y * 213, zz) + 130);
        sx[k] = (s16)(hw_div(X * 256, zz) + 160);
    }
}

/* the polygon list of one object (ceasypolylist :515-553) */
static u16 bpreg;               /* ceasypolylist's BP, kept between faces */

static void polylist(const u8 (*f)[4], int glz2)
{
    bpreg = 0xFFFF;
    for (int i = 0; i < 24; i++) {
        face_t *o = &W->faces[i];
        u16 w = 0x4000 | f[i][0];
        int n = 0;
        for (int k = 1; k < 4; k++) {           /* adddot :260-275 */
            u16 ix = f[i][k];
            if (ix == bpreg) continue;
            bpreg = ix;
            o->v[n * 2] = sx[ix]; o->v[n * 2 + 1] = sy[ix];
            n++;
        }
        if (o->v[0] == o->v[n * 2 - 2] && o->v[1] == o->v[n * 2 - 1])
            n--;
        o->n = (s16)n;
        /* checkhiddenbx (:277-304), 16-bit differences, 32-bit products */
        const s16 *v = o->v;
        s32 a = (s32)(s16)(v[0] - v[2]) * (s16)(v[1] - v[5]);
        s32 b = (s32)(s16)(v[1] - v[3]) * (s16)(v[0] - v[4]);
        s32 nn = (s32)((u32)a - (u32)b);
        u8 id = (u8)w;
        if (glz2) {                             /* demo_glz2 :403-410 */
            o->col = nn < 0 ? id : (u8)((id >> 1) & 1);
            continue;
        }
        if (nn < 0) {                           /* demo_glz :413-429 */
            u8 al = W->rolcol[id];
            W->rolcol[id] = 0; W->rolused[al] = 0;
            o->col = (u8)(((id >> 1) & 1) << 2);
            continue;
        }
        u8 cl; s16 ax;                          /* :430-447 */
        if (lightshift != 9) {
            cl = lightshift;
            u16 t1 = (u16)((u32)nn >> 8);
            u16 t2 = (u16)((t1 >> 1) | ((((u32)nn >> 16) & 1) << 15));
            ax = (s16)(t1 + t2);
        } else {
            cl = 7;
            ax = (s16)((u32)nn >> 7);
        }
        if (ax < 0) ax = 0;
        if (ax > 63) ax = 63;
        u8 ah = (u8)ax, g, bl;
        u8 al = W->rolcol[id];                     /* :449-463 */
        if (al == 0) {
            u16 bp = 2;
            for (int c = 15; c; c--) {
                if (!W->rolused[bp]) break;
                bp += 2;
            }
            al = (u8)bp;
            W->rolcol[id] = al; W->rolused[bp] = 1;
        }
        bpreg = w;
        al = (u8)(al << 3);
        o->col = al;
        if (w & 2) { bl = ah; g = (u8)(ah >> 1); }         /* :472-480 */
        else { cl = ah; g = ah; bl = ah; }
        u8 *d = &demo_dac[al * 3];
        for (int z = 0; z < 16; z++, d += 3) {  /* :486-503 setpalxxx */
            if (d >= demo_dac + 768) d -= 768;
            u8 R = (u8)(cl + (backpal[z * 3] >> 2));
            u8 G = (u8)(g + (backpal[z * 3 + 1] >> 2));
            u8 B = (u8)(bl + (backpal[z * 3 + 2] >> 2));
            d[0] = R < 64 ? R : 63; d[1] = G < 64 ? G : 63; d[2] = B < 64 ? B : 63;
        }
    }
}

/* ---------------- NEW.ASM ---------------- */

static int nec;                 /* next free (index 0 = none) */

/* __newgroup ax=1 (:310-411): the faces' edges into the row buckets */
static void add_faces(void)
{
    for (int i = 0; i < 24; i++) {
        const face_t *f = &W->faces[i];
        int n = f->n;
        for (int k = 0; k < n; k++) {
            const s16 *s = &f->v[k * 2], *d = k == n - 1 ? f->v : s + 2;
            s16 y1 = s[1], y2 = d[1], x1, x2;
            if (y1 > y2) { s16 t = y1; y1 = y2; y2 = t; x1 = d[0]; x2 = s[0]; }
            else { x1 = s[0]; x2 = d[0]; }
            u16 dy = (u16)(y2 - y1);
            if (dy == 0)
                continue;                       /* horizontal */
            if (nec >= MAX_EDGES)
                return;
            edge_t *e = &W->ne[nec];
            e->x = (s32)((u32)(u16)x1 << 16);
            e->dx = hw_div((s32)((u32)(u16)(x2 - x1) << 16), dy);
            e->y2 = y2;
            e->col = f->col;
            if (y1 < 0) {
                if (y2 <= 0)
                    continue;
                e->x += (s32)((u32)e->dx * (u16)(-y1));
                y1 = 0;
            }
            if (y1 >= 200)
                continue;   /* pass2 never reaches it (none past 255) */
            int h = W->nep[y1], dup = 0;
            for (int si = h; si; si = W->ne[si].next)
                if (W->ne[si].y2 == e->y2 && W->ne[si].x == e->x && W->ne[si].dx == e->dx) {
                    W->ne[si].col ^= e->col;       /* :384-389 */
                    dup = 1;
                    break;
                }
            if (dup)
                continue;
            e->next = (u8)h;
            W->nep[y1] = (u8)nec;
            nec++;
        }
    }
}

/* ng_pass2 (:174-290): per row the active edges sorted by x, each one
 * change (y * 320 + x, x clipped to 1..319, colour) in the list. The
 * original's "same x" merge compares x with the last colour word
 * (:263-269 cx = colour), so it never merges: kept so. */
static inline __attribute__((always_inline)) void pass2_b(void)
{
    u32 *o = PAGE(cur);
    int nlc = 0;
    u32 yad = 0;
    for (int yrow = 0; yrow < 200; yrow++, yad += 320) {
        for (int b = W->nep[yrow]; b; b = W->ne[b].next)
            W->nl[nlc++] = (u8)b;
        for (int k = 1; k < nlc; k++) {         /* insertion sort, stable */
            u8 i = W->nl[k];
            s32 x = W->ne[i].x;
            int j = k - 1;
            while (j >= 0 && x < W->ne[W->nl[j]].x) {
                W->nl[j + 1] = W->nl[j];
                j--;
            }
            W->nl[j + 1] = i;
        }
        int w = 0;
        for (int s = 0; s < nlc; s++) {
            edge_t *e = &W->ne[W->nl[s]];
            if (yrow >= e->y2)
                continue;
            W->nl[w++] = W->nl[s];
            s32 x = e->x >> 16;
            e->x += e->dx;
            if (x > 319) x = 319;
            if (x < 1) x = 1;
            *o++ = (yad + (u32)x) << 16 | e->col;
        }
        nlc = w;
    }
    *o++ = (u32)63999 << 16;
    *o = 0xFFFF0000;
}

/* ng_pass3 (:66-159): merge this list with the last one; where the XOR
 * of the colours differs, page = colour | bgpic */
#ifdef PART_PROF
/* FRT counts of the last render: 0 transform + polylist + add_faces,
 * 1 pass2, 2 pass3, 3 copy; fill_n bytes pass3 wrote, copy_n bytes copied */
static u16 prof_t[4];
static u32 fill_n, copy_n;
#endif
static int frow;                /* row of the fill position */
static const u8 *const *bgt;   /* bgpic rows: W->bg (GLENZ_CMP: or W->bgrom) */
static inline __attribute__((always_inline)) void fill(u32 from, u32 to, u8 col)
{
    while (from < to) {
        while (from >= (u32)(frow + 1) * 320)
            frow++;
        u32 x0 = from - frow * 320, x1 = to - frow * 320;
        if (x1 > 320) x1 = 320;
        u8 *d = VRAM + frow * 320;
        const u8 *s = bgt[frow];
#ifdef PART_PROF
        fill_n += x1 - x0;
#endif
        if (s)
            for (u32 x = x0; x < x1; x++) d[x] = col | s[x];
        else
            for (u32 x = x0; x < x1; x++) d[x] = col;
        if ((s16)x0 < W->dmin[dcur][frow]) W->dmin[dcur][frow] = (s16)x0;
        if ((s16)(x1 - 1) > W->dmax[dcur][frow]) W->dmax[dcur][frow] = (s16)(x1 - 1);
        from = frow * 320 + x1;
    }
}

static inline __attribute__((always_inline)) void pass3_b(void)
{
    const u32 *n = PAGE(cur), *o = PAGE(cur ^ 1);
    u32 ce = *n++, de = *o++, di = 0;
    u8 al = 0, ah = 0;
    frow = 0;
    for (;;) {
        u32 cp = ce >> 16, dp = de >> 16;
        if (dp < cp || (dp == cp && cp != 0xFFFF)) {
            if (al != ah && dp > di) fill(di, dp, al);
            di = dp;
            ah ^= (u8)de;
            de = *o++;
        } else if (dp == cp) {
            break;
        } else {
            if (al != ah && cp > di) fill(di, cp, al);
            di = cp;
            al ^= (u8)ce;
            ce = *n++;
        }
    }
}

/* the rows changed this frame or the last: page -> back buffer */
static inline __attribute__((always_inline)) void copy_changed_b(void)
{
    s16 *mn = W->dmin[dcur], *mx = W->dmax[dcur];
    s16 *pn = W->dmin[dcur ^ 1], *px = W->dmax[dcur ^ 1];
    for (int y = 0; y < 200; y++) {
        int a = mn[y] < pn[y] ? mn[y] : pn[y];
        int b = mx[y] > px[y] ? mx[y] : px[y];
        if (b < a)
            continue;
        a >>= 2; b >>= 2;
#ifdef PART_PROF
        copy_n += (u32)(b - a + 1) * 4;
#endif
        const u32 *s = (const u32 *)(VRAM + y * 320);
        volatile u32 *d = (volatile u32 *)IMG_LINE(y);
        for (int i = a; i <= b; i++)
            d[i] = s[i];
    }
    dcur ^= 1;                  /* the old "last" becomes this frame's */
    for (int y = 0; y < 200; y++) {
        W->dmin[dcur][y] = 320;
        W->dmax[dcur][y] = -1;
    }
}

static RAMCODE __attribute__((noinline)) void pass2(void) { pass2_b(); }
static RAMCODE __attribute__((noinline)) void pass3(void) { pass3_b(); }
static RAMCODE __attribute__((noinline)) void copy_changed(void) { copy_changed_b(); }
#ifdef GLENZ_CMP
/* measurement build: the same code in ROM (as before 10e91c9) */
static void __attribute__((noinline)) pass2_rom(void) { pass2_b(); }
static void __attribute__((noinline)) pass3_rom(void) { pass3_b(); }
static void __attribute__((noinline)) copy_rom(void) { copy_changed_b(); }
/* 3 ways by turns, 8 frames each: 0 bgpic read from FC.UH in ROM, code
 * in SDRAM; 1 bgpic rows in SDRAM, code in SDRAM (the normal build);
 * 2 bgpic rows in SDRAM, code in ROM. Sums per way since the start or
 * since the second object came (frame 800) */
static u32 cmp_n, cmp_two, cmp_cnt[3], cmp_a[3], cmp_b[3], cmp_f[3], cmp_c[3], cmp_k[3];
#endif
static void render(void)        /* MAIN.C:586-638 */
{
    bgt = W->bg;
#ifdef PART_PROF
    u16 q00 = frt_read();
    fill_n = copy_n = 0;
#endif
    cur ^= 1;                   /* ng_init :26-47 */
    nec = 1;
    for (int y = 0; y < 200; y++) W->nep[y] = 0;
    if (xscale > 4) {
        transform(points, rx, ry, rz, xscale, yscale, zscale,
                  oxp, ypos + 1500 + oyp, 7500 + ozp, frame < 800);
        polylist(epolys, 0);
        add_faces();
    }
    if (frame > 800 && bscale > 4) {
        transform(pointsb, 3600 - rx / 3, 3600 - ry / 3, 3600 - rz / 3,
                  bscale, bscale, bscale, oxb, ypos + 1500 + oyb, 7500 + ozb, 0);
        polylist(epolysb, 1);
        add_faces();
    }
#ifdef PART_PROF
    u16 q0 = frt_read();
    prof_t[0] = (u16)(q0 - q00);
#ifdef GLENZ_CMP
    u32 v = (cmp_n++ >> 3) % 3;
    if (v == 0)
        bgt = W->bgrom;
    if (v == 2) pass2_rom(); else pass2();
    u16 q1 = frt_read();
    if (v == 2) pass3_rom(); else pass3();
    u16 q2 = frt_read();
    if (v == 2) copy_rom(); else copy_changed();
    u16 q3 = frt_read();
    if ((u32)(frame > 800) != cmp_two) {
        cmp_two = frame > 800;
        for (int k = 0; k < 3; k++)
            cmp_cnt[k] = cmp_a[k] = cmp_b[k] = cmp_f[k] = cmp_c[k] = cmp_k[k] = 0;
    }
    cmp_cnt[v]++;
    cmp_a[v] += (u16)(q1 - q0);
    cmp_b[v] += (u16)(q2 - q1);
    cmp_f[v] += fill_n;
    cmp_c[v] += (u16)(q3 - q2);
    cmp_k[v] += copy_n;
#else
    pass2();
    u16 q1 = frt_read();
    pass3();
    u16 q2 = frt_read();
    copy_changed();
    u16 q3 = frt_read();
#endif
    prof_t[1] = (u16)(q1 - q0);
    prof_t[2] = (u16)(q2 - q1);
    prof_t[3] = (u16)(q3 - q2);
#else
    pass2();
    pass3();
    copy_changed();
#endif
    for (int a = 0; a < 48; a++)        /* the copper (:395-402) */
        demo_dac[a] = pal[a];
}

/* ---------------- the part ---------------- */

static s32 mframe(void)
{
    return (s32)(SHARED->s_tick_count - t0);
}

static void present(void)
{
    video_flip_request();
    flip_pending = 1;
    pal_pending = 1;
    bk ^= 1;
}

void glenz_init(void)
{
    fc = demo_data(DATA_GLENZFC, 0);
    sinc = (const s16 *)demo_data(DATA_GLENZSIN, 0);
    sin1024 = (const s16 *)demo_data(DATA_TECHSIN, 0);
    for (int a = 0; a < 384; a++)       /* ZOOMER.C:31-32: the DAC as it is */
        W->pal1[a] = demo_dac[a];
    zy = zya = zy2 = zframe = 0;
    ztop[0] = ztop[1] = 0;
    zbot[0] = zbot[1] = 200;
    yy = ya = bb = 0;
    for (int y = 0; y < 200; y++) W->rowsrc[y] = 0;
    phase = P_WAITMUS;
    armed = 0;
    flip_pending = pal_pending = 0;
    bk = 0;
    dcur = 0;
}

int glenz_frame(u32 steps70)
{
    if (flip_pending) {
        video_flip_wait();
        flip_pending = 0;
    }
    if (pal_pending) {
        demo_dac_upload();
        pal_pending = 0;
    }
    switch (phase) {
    case P_WAITMUS:                     /* MAIN.C:294-295 */
        if (!demo_musplus_reached(&armed, -20))
            return 0;
        t0 = SHARED->s_tick_count;
        phase = P_ZOOM;
        /* fall through: the first step now */
    case P_ZOOM: {
        u32 s;
        for (s = 0; s < steps70; s++)
            if (zoom_step()) {
                /* ZOOMER.C:65-74, MAIN.C:298-312: black, the floor's
                 * colours 0..15, the rest black */
                for (int a = 0; a < 768; a++) demo_dac[a] = 0;
                for (int a = 0; a < 48; a++) demo_dac[a] = fc[FC_PAL + a];
                phase = P_BOUNCE;
                clears = 2;
                break;
            }
        if (phase == P_ZOOM) {
            zoom_draw();
            present();
            return 0;
        }
        /* the loop's end takes no frame (no waitb): the bounce's first
         * pass is drawn in this one (MAIN.C:316-351, waitb at the end) */
        steps70 -= s;
    }
        /* fall through */
    case P_BOUNCE: {
        int ended = 0;
        for (u32 s = 0; s < steps70; s++)
            if (bounce_step()) {
                ended = 1;
                break;
            }
        if (clears) {                   /* the zoomer's buffers: clear */
            video_fill(0);
            /* mode 13h (MAIN.C:303-306): overscan colour 0. BEGLOGO set
             * the border line to colour 255, which tmppal makes grey */
            video_set_border(0);
            clears--;
        }
        floor_draw();
        present();
        if (ended) {
            phase = P_WAIT300;
            redraw = 1;                 /* the other buffer: the last floor */
        }
        return 0;
    }
    case P_WAIT300:
        if (redraw) {
            floor_draw();
            redraw--;
            present();
        }
        if (mframe() < 300)             /* :354 */
            return 0;
        main_start();                   /* :356-382 */
        phase = P_WAIT333;
        pal_pending = 1;
        return 0;
    case P_WAIT333:
        if (redraw) {
            floor_draw();
            redraw--;
            present();
        }
        if (mframe() < 333)             /* :384 */
            return 0;
        for (int a = 0; a < 48; a++) pal[a] = backpal[a];   /* :386-392 */
        armed = 0;
        phase = P_MAIN;
        return 0;
    case P_MAIN:
        if (frame >= 7000)              /* :395 */
            return 1;
        if (demo_musplus_reached(&armed, -16))  /* :397 a < 0 && a > -16 */
            return 1;
        {
#ifdef PART_PROF
            u16 p0 = frt_read();
#endif
            for (u32 s = 0; s < steps70; s++)
                main_step();
            render();
#ifdef PART_PROF
            u16 p1 = frt_read();
            /* 1: R all, S steps this frame; 2: T transform..add_faces,
             * A pass2, B pass3; 3: C copy, F bytes filled, K bytes copied
             * (hundreds) */
            char buf[40], *q = buf;
            q = text_str(q, "R"); q = text_udec(q, (u16)(p1 - p0), 5);
            q = text_str(q, " S"); q = text_udec(q, steps70, 1);
            text_draw(4, 2, buf);
            q = buf;
            q = text_str(q, "T"); q = text_udec(q, prof_t[0], 5);
            q = text_str(q, " A"); q = text_udec(q, prof_t[1], 5);
            q = text_str(q, " B"); q = text_udec(q, prof_t[2], 5);
            text_draw(4, 2 + TEXT_CH, buf);
            q = buf;
            q = text_str(q, "C"); q = text_udec(q, prof_t[3], 5);
            q = text_str(q, " F"); q = text_udec(q, fill_n / 100, 3);
            q = text_str(q, " K"); q = text_udec(q, copy_n / 100, 3);
            text_draw(4, 2 + 2 * TEXT_CH, buf);
#ifdef GLENZ_CMP
            /* lines 4-6, way 0..2: N frames (/10), A pass2 average,
             * B pass3 per 100 bytes written, C copy per 1000 bytes */
            for (int k = 0; k < 3; k++) {
                u32 n = cmp_cnt[k] ? cmp_cnt[k] : 1;
                q = buf;
                q = text_udec(q, (u32)k, 1);
                q = text_str(q, " N"); q = text_udec(q, cmp_cnt[k] / 10, 3);
                q = text_str(q, " A"); q = text_udec(q, cmp_a[k] / n, 5);
                q = text_str(q, " B"); q = text_udec(q, cmp_f[k] ? cmp_b[k] * 100 / cmp_f[k] : 0, 4);
                q = text_str(q, " C"); q = text_udec(q, cmp_k[k] ? cmp_c[k] * 1000 / cmp_k[k] : 0, 4);
                text_draw(4, 2 + (3 + k) * TEXT_CH, buf);
            }
#endif
#endif
        }
        present();
        return 0;
    }
    return 1;
}
