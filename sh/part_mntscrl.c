/*
 * MNTSCRL: the text scroller over the mountains ("Vuori-Scrolli").
 * Original: reference/SecondReality/FOREST/READ2.PAS (MNTSCRL.EXE,
 * MAKEOB.BAT) with ROUTINES.ASM putrouts; data HILLBACK.CLX (background +
 * palette), O2.SCI (the text, 640 x 31), POS1..3.DAT (the mapping).
 * C++ version: Parts/FOREST/Forest.cpp ("C++:"), same data bytes.
 * 320x200 as the original (mode 13h, READ2.PAS:101-103).
 *
 * The text window ("font") is 237 x 31. POSn.DAT lists, for each of its
 * 237*31 pixels in turn, a word count and that many screen offsets; putrouts
 * (ROUTINES.ASM:56-84) writes background + font value to each. scr(0), (1),
 * (2) use POS1, POS2, POS3 in turn, one per waitr; scr(2) also moves the
 * window one column left and takes the next text column (READ2.PAS:56-91).
 * Text pixels are + 128 (colours 128..), READ2.PAS:119.
 *
 * READ2.PAS, step by step (each "waitr" = one 70 Hz step here):
 *   :110-128 load; DAC black; background on the screen; tmppal = palette
 *            with colours 0..31 and 128..159 black; fpal = 0
 *   :132-142 64 waitr: DAC = fpal, then fpal one step toward tmppal
 *   :144-151 tmppal = palette; fpal = palette with 0..31, 128..159 black,
 *            set; text columns 0..132 into the window at 104; scp = 133
 *   :153-159 wait while dis_musplus() < 0 (no waitr in the loop)
 *   :165-182 127 waitr (y = 0..126; the C++ version does 126): on odd y
 *            DAC 0..176 = fpal and fpal 0..176 one step up; scr(sss)
 *   :184     tmppal = 0
 *   :193-224 waitr; dis_musplus() = -11 starts the fade out; while fading:
 *            if fp = 64 quit else fp+1, DAC = fpal, fpal one step down;
 *            scr(sss); until quit. ("inc(frame)" is commented out, so the
 *            veke limit 2800 does not apply; the C++ version counts frames,
 *            C++:208,212.)
 * The music waits are "reached or passed" (AGENTS.md): musplus >= 0 is a
 * state (rows 0..31 after a 0xFE), and -11 is waited for as "> -12".
 * The C++ version waits while getPlusFlags() > 0 (C++:101), the opposite
 * sign of the original's `cmp dx,0 / jl` (READ2.PAS:157-158, dx =
 * dis_musplus, DIS/DISC.ASM:102-112); the original is followed.
 *
 * Screen: the original has one page and putrouts writes only the listed
 * pixels. Here, two buffers: each scr writes the back buffer and records
 * (offset, value); after the flip the records are written into the other
 * buffer, so both hold every write.
 */
#include "demo.h"
#include "video.h"

#define DATA_HILLBACK 9         /* palette 768 + pixels 64000 */
#define DATA_O2       10        /* 31 lines x 640 */
#define DATA_POSI1    11        /* POS1..3.DAT as big-endian words */
#define FONT_W        237
#define FONT_H        31
#define FBUF_W        640
#define LOG_MAX       16384     /* writes kept for the other buffer */

static const u8 *pal, *bg, *o2;
static const u16 *posi[3];
static u8 fbuf[FBUF_W * FONT_H];
static u8 font[FONT_W * FONT_H + 1];
static u8 fpal[768], tmppal[768];
static u16 scp, sss, y, fp;
static int phase, fadeout, quit, armed, flip_pending;
static u32 wlog[LOG_MAX];       /* offset << 8 | value, 3 scr calls */
static u32 nlog;

static void scr(void)                       /* READ2.PAS:56-91 */
{
    volatile u8 *fb = IMG_LINE(0);
    const u16 *p = posi[sss];
    const u8 *f = font;
    for (u32 blocks = FONT_W * FONT_H; blocks--; f++) {     /* putrouts */
        u16 count = *p++;
        if (!count)
            continue;
        u8 v = *f;
        while (count--) {
            u16 di = *p++;
            u8 c = (u8)(bg[di] + v);
            fb[di] = c;
            if (nlog < LOG_MAX)
                wlog[nlog++] = (u32)di << 8 | c;
        }
    }
    if (sss == 2) {
        for (u32 k = 0; k < FONT_W * FONT_H; k++)            /* move font[1] -> font[0] */
            font[k] = font[k + 1];
        for (int r = 0; r < FONT_H; r++)
            font[r * FONT_W + 236] = fbuf[r * FBUF_W + scp];
        if (scp < 639)
            scp++;
    }
    sss = sss == 2 ? 0 : sss + 1;
}

void mntscrl_init(void)
{
    pal = demo_data(DATA_HILLBACK, 0);
    bg = pal + 768;
    o2 = demo_data(DATA_O2, 0);
    for (int k = 0; k < 3; k++)
        posi[k] = (const u16 *)demo_data(DATA_POSI1 + k, 0);
    for (int i = 0; i < FBUF_W * FONT_H; i++) {              /* :112-119 */
        u8 v = o2[i];
        fbuf[i] = v ? (u8)(v + 128) : 0;
    }
    for (int i = 0; i < 768; i++) {                          /* :122-128 */
        demo_dac[i] = 0;
        tmppal[i] = pal[i];
        fpal[i] = 0;
    }
    for (int i = 0; i < 32 * 3; i++) {
        tmppal[i] = 0;
        tmppal[128 * 3 + i] = 0;
    }
    demo_dac_upload();
    for (int i = 0; i <= FONT_W * FONT_H; i++)
        font[i] = 0;
    for (int k = 0; k < 2; k++) {                            /* :123 */
        demo_draw_picture(bg);
        video_set_border(0);
        video_flip();
    }
    phase = 0; y = 0; sss = 0; scp = 0; fp = 0;
    fadeout = quit = armed = flip_pending = 0;
    nlog = 0;
}

/* one waitr of the original; 1 = quit */
static int step(void)
{
    int x;
    switch (phase) {
    case 0:                                                  /* :132-142 */
        for (x = 0; x < 768; x++) demo_dac[x] = fpal[x];
        for (x = 0; x < 768; x++)
            if (fpal[x] < tmppal[x]) fpal[x]++;
        if (++y == 64) {
            for (x = 0; x < 768; x++) {                      /* :144-151 */
                tmppal[x] = pal[x];
                fpal[x] = pal[x];
            }
            for (x = 0; x < 32 * 3; x++) {
                fpal[x] = 0;
                fpal[128 * 3 + x] = 0;
            }
            for (x = 0; x < 768; x++) demo_dac[x] = fpal[x];
            for (int r = 0; r < FONT_H; r++)
                for (x = 0; x < 133; x++)
                    font[r * FONT_W + 104 + x] = fbuf[r * FBUF_W + x];
            scp = 133;
            phase = 1;
        }
        return 0;
    case 1:                                                  /* :153-159 */
        if (demo_musplus() < 0)
            return 0;
        phase = 2; y = 0; sss = 0;
        /* fall through: the wait loop has no waitr, the next one is :167 */
    case 2:                                                  /* :165-182 */
        if (y & 1) {
            for (x = 0; x <= 176 * 3 + 2; x++) demo_dac[x] = fpal[x];
            for (x = 0; x <= 176 * 3 + 2; x++)
                if (fpal[x] < tmppal[x]) fpal[x]++;
        }
        scr();
        if (++y > 63 * 2) {
            for (x = 0; x < 768; x++) tmppal[x] = 0;         /* :184 */
            phase = 3;
        }
        return 0;
    default:                                                 /* :193-224 */
        if (demo_musplus_reached(&armed, -12))               /* = -11 */
            fadeout = 1;
        if (fadeout) {
            if (fp == 64) quit = 1; else fp++;
            for (x = 0; x < 768; x++) {
                demo_dac[x] = fpal[x];
                if (fpal[x] > tmppal[x]) fpal[x]--;
            }
        }
        scr();
        return quit;
    }
}

int mntscrl_frame(u32 steps70)
{
    if (flip_pending) {
        video_flip_wait();
        flip_pending = 0;
        /* the other buffer is now the back buffer: it missed the writes of
         * the last frame (made into the buffer now shown) */
        volatile u8 *fb = IMG_LINE(0);
        for (u32 k = 0; k < nlog; k++)
            fb[wlog[k] >> 8] = (u8)wlog[k];
        nlog = 0;
    }
    int done = 0;
    for (u32 s = 0; s < steps70 && !done; s++)
        done = step();
    demo_dac_upload();
    video_flip_request();
    flip_pending = 1;
    return done;
}
