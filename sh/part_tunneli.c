/*
 * TUNNELI: the dot tunnel.
 * Original: reference/SecondReality/TUNNELI/TUN10.PAS (TUNNELI.EXE) with
 * TUNNEL.DAT (pcalc, the obj of TUN10.PAS:31) and SINIT.DAT (SINGEN.PAS).
 * C++ version: Parts/TUNNELI/Tunneli.cpp ("C++:").
 * 320x200 as the original (mode 13h, TUN10.PAS:111).
 *
 * TUN10.PAS, step by step:
 *   :99-104  tables: sinit 4097, cosit 2048 words (SINIT.DAT), pcalc
 *            [138][64] of x, y (TUNNEL.DAT): 64 points of a ring per size
 *   :121-128 palette: 64+x = (64-x) grey, then 128+x = (64-x)*3/4 grey
 *            (x = 0..64, the second loop overwrites 128); 68, 132 black;
 *            255 green (not drawn)
 *   :148     sade[z] = 16384 div (z*7+95): the ring size by depth
 *   :150-227 each frame: frames = waitb (70 Hz frames that passed); draw
 *            rings 80 down to 4; then "frames" times: new ring 100 from
 *            the sin/cos sums, all rings move one place nearer, ring 99
 *            gets colour 128 or 64 (sy and 15 > 7), 0 in the last 102
 *            frames; quit when frame = veke (1060) is seen (:3, :221)
 *   ring x:  bbc = putki[x].c + round(x/1.3); drawn only if bbc >= 64,
 *            point i at pcalc[sade[x]][i] + putki[x] - putki[5]
 *
 * Clipping: the original draws a point only if its x is 0..319 (unsigned
 * compare, :181-182) and takes the line from rows[] without a check
 * (rows[0..200] = y*320, after it other data); C++:131-145 draws only y in
 * 0..199. Here x 0..319 and y 0..199, as the C++ version.
 *
 * Screen: the original erases each point's old place (oldpos) just before
 * drawing its new place, on its single page (:175-190). Here the back
 * buffer is cleared (VDP fill) and the rings drawn each frame. Same picture
 * on the black background, except the original's erase of a later point's
 * old place could cut into a point drawn before it in the same frame.
 *
 * Timing: the runner's steps70 is the original's "frames" (70 Hz frames
 * that passed). The original draws the rings, then moves them "frames"
 * times; here the same: draw the state, then the steps.
 * The time between parts (loading TUNNELI.EXE from disk) is not in the
 * sources and not added here.
 *
 * Turbo Pascal integer / word are 16 bits: the ring positions are s16.
 */
#include "demo.h"
#include "video.h"

#define DATA_TUNNEL  7          /* tools/make_data.py: TUNNEL.DAT, s16 */
#define DATA_SINIT   8          /* tools/make_data.py: SINIT.DAT, s16 */
#define VEKE         1060       /* TUN10.PAS:3 frame count to exit */
#define NPOINTS      64

typedef struct { s16 x, y; u8 c; } rengas;

static const s16 *pcalc;        /* [138][64][2] */
static const s16 *sinit;        /* [4097] */
static const s16 *cosit;        /* [2048] */
static rengas putki[103];       /* TUN10.PAS:17 */
static u16 sade[103];
static u8 xround[81];           /* round(x / 1.3) */
static u16 sx, sy, frame;
static int flip_pending;

void tunneli_init(void)
{
    pcalc = (const s16 *)demo_data(DATA_TUNNEL, 0);
    sinit = (const s16 *)demo_data(DATA_SINIT, 0);
    cosit = sinit + 4097;                   /* TUN10.PAS:103 */

    /* palette :121-128; the DAC takes the low 6 bits, so 64 is black
     * (colour 64 = (64,64,64)). Other colours black as in C++:65-68. */
    for (int i = 0; i < 768; i++) demo_dac[i] = 0;
    for (int x = 0; x <= 64; x++)
        for (int k = 0; k < 3; k++)
            demo_dac[(64 + x) * 3 + k] = (u8)((64 - x) & 63);
    for (int x = 0; x <= 64; x++)
        for (int k = 0; k < 3; k++)
            demo_dac[(128 + x) * 3 + k] = (u8)(((64 - x) * 3 / 4) & 63);
    for (int k = 0; k < 3; k++) {
        demo_dac[68 * 3 + k] = 0;
        demo_dac[132 * 3 + k] = 0;
    }
    demo_dac[255 * 3 + 1] = 63;             /* :128 setrgb(255,0,63,0) */
    demo_dac_upload();

    for (int x = 0; x <= 100; x++) {        /* :130-135 */
        putki[x].x = 0; putki[x].y = 0; putki[x].c = 0;
    }
    for (int z = 0; z <= 100; z++)          /* :148 */
        sade[z] = (u16)(16384 / (z * 7 + 95));
    /* Turbo Pascal round(): half away from zero; x / 1.3 = 10x / 13 is never
     * a half for x = 0..80, so round = floor((20x + 13) / 26) */
    for (int x = 0; x <= 80; x++)
        xround[x] = (u8)((20 * x + 13) / 26);
    sx = 0; sy = 0; frame = 0;              /* :137-144 */
    flip_pending = 0;
    for (int k = 0; k < 2; k++) {
        video_fill(0);
        video_set_border(0);
        video_flip();
    }
}

static void draw_rings(void)                /* TUN10.PAS:152-198 */
{
    volatile u8 *fb = IMG_LINE(0);
    s16 x5 = putki[5].x, y5 = putki[5].y;
    for (int x = 80; x >= 4; x--) {
        u8 bbc = (u8)(putki[x].c + xround[x]);
        if (bbc < 64)
            continue;
        s16 bx = (s16)(putki[x].x - x5);
        s16 by = (s16)(putki[x].y - y5);
        const s16 *p = pcalc + sade[x] * NPOINTS * 2;
        for (int i = 0; i < NPOINTS; i++, p += 2) {
            u16 di = (u16)(p[0] + bx);
            if (di > 319)                   /* :181-182 */
                continue;
            s16 y = (s16)(p[1] + by);
            if ((u16)y > 199)               /* C++:136-139 */
                continue;
            fb[(u32)y * IMG_W + di] = bbc;
        }
    }
}

/* one 70 Hz frame of TUN10.PAS:200-225; 1 = quit */
static int step(void)
{
    putki[100].x = (s16)(cosit[sy & 2047] - sinit[(u16)(sy * 3) & 4095] - cosit[sx & 2047]);
    /* + sinit[y and 4095]: y is 0 here (set at :93, the loops use x, z) */
    putki[100].y = (s16)(sinit[(u16)(sx * 2) & 4095] - cosit[sx & 2047] + sinit[0]);
    for (int i = 0; i < 100; i++)           /* :204 move putki[1..100] down */
    {   /* field by field: a struct copy would call memcpy (no C library) */
        putki[i].x = putki[i + 1].x;
        putki[i].y = putki[i + 1].y;
        putki[i].c = putki[i + 1].c;
    }
    sy++;
    sx++;
    putki[99].c = (sy & 15) > 7 ? 128 : 64;
    if (frame >= VEKE - 102)
        putki[99].c = 0;
    if (frame == VEKE)
        return 1;
    frame++;
    return 0;
}

int tunneli_frame(u32 steps70)
{
    if (flip_pending) {
        video_flip_wait();
        flip_pending = 0;
    }
    video_fill(0);
    draw_rings();
    video_flip_request();
    flip_pending = 1;
    for (u32 s = 0; s < steps70; s++)
        if (step())
            return 1;
    return 0;
}
