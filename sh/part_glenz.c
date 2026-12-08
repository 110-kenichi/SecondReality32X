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
 * The original draws into its one page as the frame goes. Here each row
 * is put together from the frame's edges and written straight to the
 * back buffer (see gz_unit), then the buffers swap. bgpic is the floor:
 * each row is a row of FC.UH or black (rowsrc), as the bounce leaves
 * them.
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
#include "split.h"
#ifdef PART_PROF
#include "frt.h"
#include "text.h"
#endif

#define DATA_TECHSIN   47       /* SIN1024.INC (GLENZ's is the same bytes) */
#define DATA_GLENZFC   49       /* FC.UH: 16 header + 768 palette + 320x200 */
#define DATA_GLENZSIN  50       /* MATHSIN.INC: sintable16 900 + costable16 */
#define FC_PAL         16
#define FC_PIX         784

#define MAX_EDGES      128      /* 73 at most */

enum { P_WAITMUS, P_ZOOM, P_BOUNCE, P_WAIT300, P_WAIT333, P_MAIN, P_END };

/* faces of one object (ceasypolylist), edges (NEW.ASM ne) */
typedef struct { s16 n; u8 col; s16 v[6]; } face_t;
typedef struct { s32 x, dx; s16 y1, y2; u8 col, next; } edge_t;   /* x at row y1 */

/* in the work area (sh/work.h) */
typedef struct {
    edge_t ne[MAX_EDGES];
    s16 omin[2][200], omax[2][200];     /* per buffer: the object's x
                                         * range drawn there last */
    const u8 *rowsrc[200];      /* the page's floor rows: FC rows or 0 */
    const u8 *bg[200];          /* bgpic: the same */
    face_t faces[24];
    u8 rolcol[256], rolused[256];       /* VEC.ASM:396-397 */
    u8 nep[200];                /* first edge starting on a row */
    u8 pal1[384];               /* ZOOMER.C pal1, colours 0..127 */
    u8 bgrow[200 - 126][320];   /* bgpic's floor rows (126.., see
                                 * floor_draw) copied out of the ROM:
                                 * the rows read them for every byte they
                                 * writes (2026-12-08 hardware p3prof: B
                                 * 10194 FRT for 3500 bytes) */
    /* rows 150..199 (wiped at frames 765..789, MAIN.C:554-556): the last
     * frame's colour per pixel, and a bit per pixel: still 0 since the
     * wipe (vram zeroed there; ng_pass3 writes only where the colour
     * changes). Colours use all 8 bits (rolcol << 3). */
    u8 lcol[50][320];
    u8 stale[50][40];
    s16 plo[50], phi[50];       /* the last frame's x range with colour */
    u8 track;                   /* lcol kept: from the fade (MAIN.C:544
                                 * frame>700), well before the wipe */
    u8 rtrack[50];              /* the row still needs lcol: until the
                                 * wipes end (790) and then while it has
                                 * stale pixels */
    s16 scnt[50];               /* stale pixels in the row */
#ifdef GLENZ_CMP
    u32 rowbuf[2][80];          /* p3cmp: per CPU, the row put together
                                 * byte by byte (as e68ee96) */
    u8 wmode;                   /* p3cmp: 0 rowbuf, 1 words (this frame) */
#endif
} gz_work;
typedef char gz_work_fits[sizeof(gz_work) <= PART_WORK_BYTES ? 1 : -1];
#define W ((gz_work *)part_work)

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
        if (s && y >= 126) {            /* (none above: floor_draw) */
            u32 *b = (u32 *)W->bgrow[y - 126];
            for (int i = 0; i < 80; i++) b[i] = s[i];
            W->bg[y] = W->bgrow[y - 126];
        }
        W->omin[0][y] = W->omin[1][y] = 320;    /* both buffers: bgpic */
        W->omax[0][y] = W->omax[1][y] = -1;
    }
    W->track = 0;
    for (int t = 0; t < 50; t++) {
        W->rtrack[t] = 0;
        W->scnt[t] = 0;
    }
    for (int y = 0; y < 50; y++) {      /* no colour yet */
        u32 *l = (u32 *)W->lcol[y];
        for (int i = 0; i < 80; i++) l[i] = 0;
        for (int i = 0; i < 40; i++) W->stale[y][i] = 0;
        W->plo[y] = 320;
        W->phi[y] = -1;
    }
    for (int i = 0; i < 256; i++) W->rolcol[i] = W->rolused[i] = 0;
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
        if (!W->track) {        /* lcol from here: all of the rows once */
            W->track = 1;
            for (int t = 0; t < 50; t++) {
                W->rtrack[t] = 1;
                W->plo[t] = 0;
                W->phi[t] = 319;
            }
        }
        if (frame < 765) {
            b = 764 - frame; if (b < 0) b = 0;
            for (a = 0; a < 48; a++) pal[a] = (u8)(backpal[a] * b / 64);
        } else if (frame < 790) {
            y = 150 + (frame - 765) * 2;            /* rows y, y + 1 */
            for (int k = y; k < y + 2; k++) {
                W->bg[k] = 0;                       /* both buffers: the row again */
                W->omin[0][k] = W->omin[1][k] = 0;
                W->omax[0][k] = W->omax[1][k] = 319;
                /* :556 vram row = 0: stale where the colour is not 0
                 * (where it is 0, a pixel that changes is drawn and one
                 * that does not is 0, as without the wipe) */
                int t = k - 150, c = 0;
                for (int x = 0; x < 320; x++) {
                    u8 m = (u8)(1 << (x & 7));
                    if (W->lcol[t][x]) {
                        W->stale[t][x >> 3] |= m;
                        c++;
                    } else {
                        W->stale[t][x >> 3] &= (u8)~m;
                    }
                }
                W->scnt[t] = (s16)c;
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
        if (frame >= 790)                   /* no more wipes (:552) */
            for (int t = 0; t < 50; t++)
                if (!W->scnt[t]) W->rtrack[t] = 0;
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
            e->y1 = y1;
            e->next = (u8)h;
            W->nep[y1] = (u8)nec;
            nec++;
        }
    }
}

/* ---- drawing: by units of rows over both SH2s ----
 * (user decisions 2026-12-08 "GLENZ を 2 つの SH2 で分けて" and "各行を
 * 表示用の画面へ直接塗る"; hardware p3cmp: with both objects pass2 about
 * 9800, pass3 about 24000, the page copy about 6000 FRT, the same with
 * code and bgpic in ROM or SDRAM: SDRAM writes)
 *
 * The original keeps one page and pass3 writes colour | bgpic where the
 * XOR of the colours (left of each change in the row's list) differs
 * from the last frame's. So its page is colour | bgpic everywhere; here
 * each row is put together from this frame's changes alone and written
 * to the back buffer over the object's x range now and when this buffer
 * was drawn last (bgpic there now). A row's colours XOR to 0 (each face
 * crosses a row with two edges of its colour; shared edges carry both
 * colours, NEW.ASM:384-389), so rows are on their own, and the two SH2s
 * take units of 8 rows (sh/split.h). The PC model of the original
 * (16-bit ints, the ASM register by register) matches the shown buffer
 * in every frame, also with the units in a random order. */
/* a word put together pixel by pixel (big-endian: first pixel in the
 * top byte); the PC model of the original (little-endian) swaps it */
#ifndef GZ_WORD
#define GZ_WORD(w) (w)
#endif
#define GZ_UR      8            /* rows a unit */
#define GZ_UNITS   (200 / GZ_UR)
#define GZ_ACT     48           /* active edges (34 at most, see the top) */

/* ng_pass2 (:174-290) for rows y0..y0+7: per row the active edges sorted
 * by x, each one change (x clipped to 1..319, colour); the original's
 * "same x" merge compares x with the last colour word (:263-269 cx =
 * colour), so it never merges. Then the row: colour = XOR of the changes
 * at or left of x, | bgpic. */
static RAMCODE __attribute__((noinline)) void gz_unit(u32 u, u32 cpu)
{
    int y0 = (int)u * GZ_UR;
    s32 ax[GZ_ACT];
    u8 ai[GZ_ACT];
    s16 ex[GZ_ACT];
    u8 ec[GZ_ACT];
    int na = 0;
    for (int i = 1; i < nec; i++) {             /* active at y0, from above */
        const edge_t *e = &W->ne[i];
        if (e->y1 >= y0 || e->y2 <= y0 || na >= GZ_ACT)
            continue;
        ax[na] = (s32)((u32)e->x + (u32)e->dx * (u32)(y0 - e->y1));
        ai[na++] = (u8)i;
    }
    (void)cpu;
    for (int yrow = y0; yrow < y0 + GZ_UR; yrow++) {
        for (int b = W->nep[yrow]; b && na < GZ_ACT; b = W->ne[b].next) {
            ax[na] = W->ne[b].x;
            ai[na++] = (u8)b;
        }
        for (int k = 1; k < na; k++) {          /* insertion sort, stable */
            s32 x = ax[k];
            u8 i = ai[k];
            int j = k - 1;
            while (j >= 0 && x < ax[j]) {
                ax[j + 1] = ax[j]; ai[j + 1] = ai[j];
                j--;
            }
            ax[j + 1] = x; ai[j + 1] = i;
        }
        int w = 0, n = 0;
        for (int k = 0; k < na; k++) {
            const edge_t *e = &W->ne[ai[k]];
            if (yrow >= e->y2)
                continue;
            s32 x = ax[k] >> 16;
            ax[w] = ax[k] + e->dx;
            ai[w++] = ai[k];
            if (x > 319) x = 319;
            if (x < 1) x = 1;
            ex[n] = (s16)x;
            ec[n++] = e->col;
        }
        na = w;
        /* x range with colour: first change .. before the last */
        int lo = n ? ex[0] : 320, hi = n ? ex[n - 1] - 1 : -1;
        s16 *om0 = &W->omin[bk][yrow], *om1 = &W->omax[bk][yrow];
        int a = lo < *om0 ? lo : *om0, b = hi > *om1 ? hi : *om1;
        *om0 = (s16)lo;
        *om1 = (s16)hi;
        u8 *lc = 0, *st = 0;
        if (yrow >= 150 && W->rtrack[yrow - 150]) {    /* last frame's range too */
            int t = yrow - 150;
            lc = W->lcol[t];
            st = W->stale[t];
            if (W->plo[t] < a) a = W->plo[t];
            if (W->phi[t] > b) b = W->phi[t];
            W->plo[t] = (s16)lo;
            W->phi[t] = (s16)hi;
        }
        if (b < a)
            continue;
        /* 4 pixels a word, put together in a register and written to
         * the back buffer (2026-12-08 hardware p3prof: J 19043 with the
         * row put together byte by byte in SDRAM first) */
        const u8 *s = W->bg[yrow];
        const u32 *sw = (const u32 *)s;
        volatile u32 *d = (volatile u32 *)IMG_LINE(yrow);
#ifdef GLENZ_CMP
        if (!W->wmode) {        /* e68ee96: rowbuf in SDRAM, then a copy */
            u8 *rb = (u8 *)W->rowbuf[cpu];
            int a4 = a & ~3, b4 = b | 3, x = a4, kk = 0;
            u8 cc = 0;
            while (kk < n && ex[kk] <= x)
                cc ^= ec[kk++];
            while (x <= b4) {
                int nx = kk < n && ex[kk] <= b4 ? ex[kk] : b4 + 1;
                if (lc)
                    for (; x < nx; x++) {
                        u8 m = (u8)(1 << (x & 7));
                        if (lc[x] == cc && (st[x >> 3] & m)) {
                            rb[x] = 0;
                            continue;
                        }
                        if (st[x >> 3] & m) {
                            st[x >> 3] &= (u8)~m;
                            W->scnt[yrow - 150]--;
                        }
                        lc[x] = cc;
                        rb[x] = s ? cc | s[x] : cc;
                    }
                else if (s)
                    for (; x < nx; x++) rb[x] = cc | s[x];
                else
                    for (; x < nx; x++) rb[x] = cc;
                while (kk < n && ex[kk] == nx)
                    cc ^= ec[kk++];
            }
            const u32 *rw = (const u32 *)rb;
            for (int i = a4 >> 2; i <= b4 >> 2; i++)
                d[i] = rw[i];
            continue;
        }
#endif
        u32 col = 0;
        int k = 0;
        while (k < n && ex[k] <= (a & ~3))
            col ^= ec[k++];
        for (int i = a >> 2; i <= b >> 2; i++) {
            int x0 = i << 2;
            u32 w;
            if (lc && ((st[x0 >> 3] >> (x0 & 7)) & 0xF)) {
                /* stale pixels in the word: pixel by pixel */
                w = 0;
                int t = yrow - 150;
                for (int x = x0; x < x0 + 4; x++) {
                    while (k < n && ex[k] <= x)
                        col ^= ec[k++];
                    u8 m = (u8)(1 << (x & 7)), v;
                    if (lc[x] == (u8)col && (st[x >> 3] & m)) {
                        v = 0;                  /* unchanged since the wipe */
                    } else {
                        if (st[x >> 3] & m) {
                            st[x >> 3] &= (u8)~m;
                            W->scnt[t]--;
                        }
                        lc[x] = (u8)col;
                        v = (u8)(s ? col | s[x] : col);
                    }
                    w = w << 8 | v;
                }
                d[i] = GZ_WORD(w);
                continue;
            }
            if (k >= n || ex[k] > x0 + 3) {
                w = col * 0x01010101u;          /* no change in the word */
            } else {
                w = 0;
                for (int x = x0; x < x0 + 4; x++) {
                    while (k < n && ex[k] <= x)
                        col ^= ec[k++];
                    w = w << 8 | col;
                }
                w = GZ_WORD(w);
            }
            if (lc)                             /* the colours, a word */
                ((u32 *)lc)[i] = w;
            d[i] = s ? w | sw[i] : w;
        }
    }
}

RAMCODE void glenz_slave(u32 kind, u32 a, const void *b, u32 seq)
{
    (void)kind; (void)a; (void)b;
    u32 tag = SPLIT_SLAVE_TAG(seq);
    cache_purge();              /* the edges as the master wrote them */
    SPLIT(1, tag, GZ_UNITS, gz_unit(u, 1), );
}

#ifdef PART_PROF
static u16 prof_t[2];           /* FRT: transform .. add_faces; the units */
static u32 prof_u;              /* units the slave did */
#endif
static void render(void)        /* MAIN.C:586-638 */
{
#ifdef PART_PROF
    u16 q00 = frt_read();
#endif
    nec = 1;                    /* ng_init :26-47 */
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
#endif
#ifdef GLENZ_CMP
    W->wmode ^= 1;      /* every other frame (the slave reads it after
                         * its cache_purge) */
#endif
    split_post(JOB_GLENZ, 0, 0, GZ_UNITS);
    u32 w = SPLIT(0, 0, GZ_UNITS, gz_unit(u, 0), );
    SPLIT_REST(w, GZ_UNITS, gz_unit(u, 0));
#ifdef PART_PROF
    prof_u = w < GZ_UNITS ? GZ_UNITS - SPLIT_NUM(SPLIT_CT(split_from)) : 0;
#endif
    cache_purge();              /* the slave's x ranges */
#ifdef PART_PROF
    prof_t[1] = (u16)(frt_read() - q0);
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
}

int glenz_frame(u32 steps70)
{
    if (flip_pending) {
        video_flip_wait();
        flip_pending = 0;
    }
    if (pal_pending) {
        demo_dac_upload();
#ifdef PART_PROF
        /* measurement build only: the overlay's colours (text.h) as in
         * part_lens.c (2026-12-08: the numbers took the picture's colours
         * 1 and 2 and were hard to read); the picture's 1 and 2 change */
        static const u16 tp[2] = { COLOR(31, 31, 31), COLOR(0, 0, 8) };
        video_set_palette(tp, PAL_TEXT_FG, 2);
#endif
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
            /* 1: R all, S steps this frame; 2: T transform .. row
             * starts, J the units on both SH2s (edges, rows, writes),
             * U units the slave did */
            static u16 rmax;
            if ((u16)(p1 - p0) > rmax) rmax = (u16)(p1 - p0);
            char buf[40], *q = buf;
            q = text_str(q, "R"); q = text_udec(q, (u16)(p1 - p0), 5);
            q = text_str(q, " S"); q = text_udec(q, steps70, 1);
            q = text_str(q, " X"); q = text_udec(q, rmax, 5);
            text_draw(4, 2, buf);
            q = buf;
            q = text_str(q, "T"); q = text_udec(q, prof_t[0], 5);
            q = text_str(q, " J"); q = text_udec(q, prof_t[1], 5);
            q = text_str(q, " U"); q = text_udec(q, prof_u, 2);
            text_draw(4, 2 + TEXT_CH, buf);
#ifdef GLENZ_CMP
            /* 3: per way, J over its last 32 frames: B rowbuf (e68ee96)
             * average / maximum, W words (direct) average / maximum */
            static u32 jsum[2], jn[2];
            static u16 jmx[2], javg[2], jmax[2];
            u32 m = W->wmode;
            jsum[m] += prof_t[1];
            if (prof_t[1] > jmx[m]) jmx[m] = prof_t[1];
            if (++jn[m] == 32) {
                javg[m] = (u16)(jsum[m] / 32);
                jmax[m] = jmx[m];
                jsum[m] = jn[m] = 0;
                jmx[m] = 0;
            }
            q = buf;
            q = text_str(q, "B"); q = text_udec(q, javg[0], 5);
            q = text_str(q, " "); q = text_udec(q, jmax[0], 5);
            q = text_str(q, " W"); q = text_udec(q, javg[1], 5);
            q = text_str(q, " "); q = text_udec(q, jmax[1], 5);
            text_draw(4, 2 + 2 * TEXT_CH, buf);
#endif
#endif
        }
        present();
        return 0;
    }
    return 1;
}
