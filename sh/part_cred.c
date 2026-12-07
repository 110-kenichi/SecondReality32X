/*
 * CRED: the credits, 21 screens: a picture slides in from the right while
 * the text below it comes up, stays, then the picture goes out to the left
 * and the text down. Original: reference/SecondReality/CREDITS/MAIN.C (+
 * TWEAK.ASM, INCLUDE.ASM / INCLUD2.ASM pictures and FONA.INC). C++
 * version: Parts/CREDITS/CREDITS_MAIN.cpp ("C++:"), with the final texts
 * (its "W32 PORT CHANGE (updated from final)" lines: the repository's
 * MAIN.C is older, as its pictures, docs/HANDOFF.md) and the final
 * pictures (CREDITS_MAIN_Data.cpp, tools/make_data.py entry 43).
 *
 * ---- The original ----
 *
 * init (MAIN.C:182-251, C++ credits_init): fonap / fonaw of the font's
 * characters (tools/make_data.py cred_font); each picture's palette moved
 * up 16 colours, colours 0..9 = grey 7 a (the font's 10 levels).
 * screenin (MAIN.C:139-180, C++ :82-138), for each picture:
 *   clear the screen (black), waitb, setpalette (256 colours)
 *   the text, centred at 160, lines at y = 16, 58, 100, 142 (FONAY + 10)
 *   in the lower half (a 320x200 split screen), the picture (160x100,
 *   colours + 16) at x 80..239 of the upper half, its lines doubled
 *   (C++ reconstitute_split: 320x400, upper rows i -> picture row i / 2)
 *   for (y = 200*128; y > 0; y = y*12/13) { waitb; text down by y/128
 *     lines of the 400 (setsplit); picture right by y/80 pixels }
 *   200 x waitb
 *   for (y = 0, v = 0; y < 128*200; y += v, v += 15) { waitb; text down
 *     by y/128; picture left by y/80 }
 * The `for (a = 0; a < 10000; a++);` delay in the loops is not timed.
 * The part ends after the 21st screen.
 *
 * ---- Here ----
 *
 * 400 lines -> 200 as the other 400-line parts (as JPLOGO): display line r
 * shows the original's line 2 r. Upper half: picture row r. Lower half:
 * text row i = 2 r - 200 - v (v = y / 128), shown as the 2-line box filter
 * row i >> 1 of the text (the font is filtered by row pairs; the text
 * lines start at even rows, so filtering the font = filtering the text;
 * rounded half up as ALKU's font). Image lines per buffer:
 *   0..99     the picture moved by h (drawn again when h changed)
 *   100..199  the filtered text (drawn into both buffers once a screen)
 *   200       black (BLACK_BYTE)
 * The line table shows them (or the black line).
 * The picture lines come from four copies in part_work, shifted by 0..3
 * bytes, so every frame buffer long is one aligned read.
 *
 * Time: one waitb a step (sh/demo.c 7 / 6 a VBlank). The time a screen's
 * setup takes (CPU bound in the original too: text, picture) is not added:
 * the first call after it counts one step (as BEGLOGO).
 */
#include "hw.h"
#include "demo.h"
#include "video.h"
#include "work.h"
#ifdef PART_PROF
#include "frt.h"
#include "text.h"
#include "shared.h"
#endif

#define DATA_CRPICS    43       /* 21 x (16 + 768 palette + 160x100) */
#define DATA_CRFONT    44       /* fonap 256 x u16, fonaw 256, 16 x 1500 */

#define NPIC           21
#define PIC_BYTES      16784
#define PIC_W          160
#define PIC_H          100
#define FONT_W         1500
#define FONT_H         16       /* the filtered rows (FONAY 32 / 2) */
#define TXT_LINE       100      /* image line of text row 0 */

/* part_work: the picture shifted by 0..3 bytes (rows of CP_W), the text */
#define CP_W           168      /* 3 + 160, in longs: 42 */
#define CP_L           (CP_W / 4)
#define CP_OFF(k)      ((k) * PIC_H * CP_W)
#define TXT_OFF        (4 * PIC_H * CP_W)          /* 67200 */
#define TXT_BYTES      (IMG_W * 100)               /* 32000 */

#define Y0             (200 * 128)
#define H_NONE         0x7FFF

/* MAIN.C:46-136 with the C++ version's final texts (CREDITS_MAIN.cpp
 * :229-336): strings, an empty one ends */
static const char *const texts[NPIC] = {
    "GRAPHICS - MARVEL\0MUSIC - SKAVEN\0CODE - WILDFIRE\0",
    "GRAPHICS - MARVEL\0MUSIC - SKAVEN\0CODE - PSI\0OBJECTS - WILDFIRE\0",
    "GRAPHICS - MARVEL\0MUSIC - SKAVEN\0CODE - WILDFIRE\0ANIMATION - TRUG\0",
    "\0GRAPHICS - PIXEL\0",
    "GRAPHICS - PIXEL\0MUSIC - PURPLE MOTION\0CODE - PSI\0",
    "\0MUSIC - PURPLE MOTION\0CODE - TRUG\0",
    "\0MUSIC - PURPLE MOTION\0CODE - PSI\0",
    "\0MUSIC - PURPLE MOTION\0CODE - PSI\0",
    "\0GRAPHICS - PIXEL\0MUSIC - PURPLE MOTION\0",
    "GRAPHICS - PIXEL\0MUSIC - PURPLE MOTION\0CODE - TRUG\0RENDERING - TRUG\0",
    "SKETCH - SKAVEN\0GRAPHICS - PIXEL\0MUSIC - PURPLE MOTION\0CODE - PSI\0",
    "SKETCH - SKAVEN\0GRAPHICS - PIXEL\0MUSIC - PURPLE MOTION\0CODE - PSI\0",
    "\0MUSIC - PURPLE MOTION\0CODE - WILDFIRE\0",
    "\0MUSIC - PURPLE MOTION\0CODE - WILDFIRE\0",
    "\0MUSIC - PURPLE MOTION\0CODE - PSI\0",
    "GRAPHICS - PIXEL\0MUSIC - PURPLE MOTION\0CODE - TRUG\0RENDERING - TRUG\0",
    "\0MUSIC - PURPLE MOTION\0CODE - PSI\0",
    "GRAPHICS - MARVEL\0MUSIC - PURPLE MOTION\0CODE - PSI\0",
    "MUSIC - SKAVEN\0CODE - PSI\0WORLD - TRUG\0",
    "GRAPHICS - PIXEL\0MUSIC - SKAVEN\0",
    "GRAPHICS - PIXEL\0MUSIC - SKAVEN\0CODE - WILDFIRE\0",
};

enum { S_PRE, S_IN, S_HOLD, S_OUT, S_DONE };
static int scr, st, y, v, hold;
static int show, dv, dh;                /* display: shown?, text down, picture x */
static int fresh, flip_pending, bb;
static s16 pic_h[2];                    /* the h a buffer's picture has */
static const u8 *fp;                    /* the filtered font rows */
static const u16 *fonap;
static const u8 *fonaw;

#ifdef PART_PROF
static u16 t_draw, t_max, n_over, t_set;
#define TEXT_Y  203                     /* text lines after the black line */
#endif

static void set_lines(void)
{
    volatile u16 *lt = MARS_FRAMEBUFFER;
    for (int i = 0; i < 256; i++) {
        int r = i - IMG_TOP;
        u32 byte = BLACK_BYTE;
        if (show && r >= 0 && r < IMG_H) {
            if (r < PIC_H) {
                byte = IMG_BYTE + (u32)r * IMG_W;
            } else {
                int j = (2 * r - 200 - dv) >> 1;
                if (j >= 0 && j < 100)
                    byte = IMG_BYTE + (u32)(TXT_LINE + j) * IMG_W;
            }
        }
        lt[i] = (u16)(byte >> 1);
    }
#ifdef PART_PROF
    for (int i = 0; i < 2 * TEXT_CH; i++)
        lt[IMG_TOP + 2 + i] = (u16)((IMG_BYTE + (u32)(TEXT_Y + i) * IMG_W) >> 1);
#endif
}

/* the back buffer's lines 0..99: the picture at x0 = 80 + h, 0 around */
static RAMCODE void draw_picture(int h)
{
    int x0 = 80 + h, s = x0 & 3;
    int l0 = (x0 - s) >> 2;             /* long of the copy's long 0 */
    int a = l0 < 0 ? 0 : l0 > IMG_W / 4 ? IMG_W / 4 : l0;
    int b = l0 + CP_L;
    if (b > IMG_W / 4)
        b = IMG_W / 4;
    if (b < a)
        b = a;
    const u32 *src = (const u32 *)((u8 *)part_work + CP_OFF(s)) + (a - l0);
    for (int r = 0; r < PIC_H; r++) {
        volatile u32 *d = (volatile u32 *)IMG_LINE(r);
        const u32 *p = src;
        int i = 0;
        for (; i < a; i++)
            d[i] = 0;
        for (; i < b; i++)
            d[i] = *p++;
        for (; i < IMG_W / 4; i++)
            d[i] = 0;
        src += CP_L;
    }
}

/* the back buffer's lines 100..199: the text */
static void copy_text(void)
{
    const u32 *s = (const u32 *)((u8 *)part_work + TXT_OFF);
    volatile u32 *d = (volatile u32 *)IMG_LINE(TXT_LINE);
    for (int i = 0; i < TXT_BYTES / 4; i++)
        d[i] = s[i];
}

/* MAIN.C prt / prtc (C++ credits_prt / credits_prtc) at half height:
 * filtered row y / 2 (y even) */
static const char *prtc(int x, int y, const char *txt)
{
    int w = 0;
    const char *t = txt;
    while (*t)
        w += fonaw[(u8)*t++] + 2;
    x -= w / 2;
    u8 *row = (u8 *)part_work + TXT_OFF + (u32)(y >> 1) * IMG_W;
    for (; *txt; txt++) {
        int cw = fonaw[(u8)*txt];
        const u8 *f = fp + fonap[(u8)*txt];
        for (int r = 0; r < FONT_H; r++)
            for (int c = 0; c < cw; c++)
                row[r * IMG_W + x + c] = f[r * FONT_W + c];
        x += cw + 2;
    }
    return t + 1;
}

/* screenin up to its loops: palette, text, picture (the picture copies
 * and the text into both buffers); the screen stays black */
static void screen_setup(void)
{
    const u8 *pic = demo_data(DATA_CRPICS, 0) + scr * PIC_BYTES;
    const u8 *pal = pic + 16;
    /* the shown buffer black first (the palette changes now) */
    show = 0;
    set_lines();
    video_flip();
    bb ^= 1;
    /* MAIN.C:228-250 */
    for (int i = 0; i < 48; i++)
        demo_dac[i] = pal[i];
    for (int i = 48; i < 768; i++)
        demo_dac[i] = pal[i - 48];
    for (int a = 0; a < 10; a++)
        demo_dac[a * 3] = demo_dac[a * 3 + 1] = demo_dac[a * 3 + 2] = (u8)(7 * a);
    demo_dac_upload();
#ifdef PART_PROF
    {
        static const u16 tp[2] = { COLOR(31, 0, 0), COLOR(0, 0, 8) };
        video_set_palette(tp, PAL_TEXT_FG, 2);
    }
#endif
    /* the picture, colours + 16, shifted by 0..3 bytes */
    {
        const u32 *px = (const u32 *)(pic + 16 + 768);   /* ROM: read once */
        u8 *c0 = (u8 *)part_work + CP_OFF(0);
        for (int r = 0; r < PIC_H; r++) {
            u32 *w = (u32 *)(c0 + r * CP_W);
            for (int i = 0; i < PIC_W / 4; i++)
                w[i] = px[r * (PIC_W / 4) + i] + 0x10101010u;   /* bytes < 240 */
            for (int i = PIC_W / 4; i < CP_L; i++)
                w[i] = 0;
        }
        for (int k = 1; k < 4; k++) {
            u8 *b = (u8 *)part_work + CP_OFF(k);
            for (int r = 0; r < PIC_H; r++) {
                u8 *o = b + r * CP_W;
                const u8 *s0 = c0 + r * CP_W;
                for (int x = 0; x < k; x++)
                    o[x] = 0;
                for (int x = 0; x < CP_W - k; x++)
                    o[k + x] = s0[x];
            }
        }
    }
    /* MAIN.C:146 */
    {
        u32 *w = (u32 *)((u8 *)part_work + TXT_OFF);
        for (int i = 0; i < TXT_BYTES / 4; i++)
            w[i] = 0;
        const char *t = texts[scr];
        int ty = 16;
        while (*(t = prtc(160, ty, t)))
            ty += 2 * FONT_H + 10;
    }
    copy_text();
    video_flip();
    bb ^= 1;
    copy_text();
    pic_h[0] = pic_h[1] = H_NONE;
}

void cred_init(void)
{
    const u8 *f = demo_data(DATA_CRFONT, 0);
    fonap = (const u16 *)f;
    fonaw = f + 512;
    fp = f + 768;
    /* the screen black; the palette stays (MAIN.C: tw_opengraph, then
     * screenin's clear before its setpalette) */
    show = 0;
    for (int i = 0; i < 2; i++) {
        video_set_border(0);
        set_lines();
        video_flip();
    }
    bb = 0;
    scr = 0;
    st = S_PRE;
    fresh = 0;
    flip_pending = 0;
#ifdef PART_PROF
    t_max = n_over = 0;
#endif
}

int cred_frame(u32 s)
{
    if (flip_pending) {
        video_flip_wait();
        flip_pending = 0;
        bb ^= 1;
    }
    if (st == S_DONE)
        return 1;
    if (fresh && s) {                   /* the setup's VBlanks not counted */
        s = 1;
        fresh = 0;
    }
#ifdef PART_PROF
    u16 t0 = frt_read();
#endif
    for (u32 i = 0; i < s && st != S_DONE; i++) {
        switch (st) {
        case S_PRE:                     /* :144 waitb, then :145-149 */
            screen_setup();
            st = S_IN;
            y = Y0;
            fresh = 1;
            i = s;                      /* the rest of the steps: setup time */
            break;
        case S_IN:                      /* :151-166 */
            show = 1;
            dv = y >> 7;
            dh = hw_div(y, 80);
            y = hw_div(y * 12, 13);
            if (y <= 0) {
                st = S_HOLD;
                hold = 0;
            }
            break;
        case S_HOLD:                    /* :168 */
            if (++hold == 200) {
                st = S_OUT;
                y = v = 0;
            }
            break;
        case S_OUT:                     /* :170-185 */
            dv = y >> 7;
            dh = -hw_div(y, 80);
            y += v;
            v += 15;
            if (y >= Y0)                /* (shown until the next waitb;
                                           then screenin's clear) */
                st = ++scr < NPIC ? S_PRE : S_DONE;
            break;
        }
    }
#ifdef PART_PROF
    u16 t1 = frt_read();
#endif
    if (show && pic_h[bb] != dh) {
        draw_picture(dh);
        pic_h[bb] = (s16)dh;
    }
#ifdef PART_PROF
    u16 t2 = frt_read();
#endif
    set_lines();
#ifdef PART_PROF
    t_set = (u16)(frt_read() - t2);
    t_draw = (u16)(t2 - t1);
    if (t_draw > t_max)
        t_max = t_draw;
    if (t_draw > 12000)
        n_over++;
    (void)t0;
    {
        for (int yy = TEXT_Y; yy < TEXT_Y + 2 * TEXT_CH; yy++) {
            volatile u32 *d = (volatile u32 *)IMG_LINE(yy);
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
        q = text_str(q, " P"); q = text_udec(q, (u32)scr, 1);
        q = text_str(q, " S"); q = text_udec(q, t_set, 1);
        text_draw(4, TEXT_Y + TEXT_CH, buf);
    }
#endif
    video_flip_request();
    flip_pending = 1;
    if (st == S_DONE) {
        video_flip_wait();
        flip_pending = 0;
        return 1;
    }
    return 0;
}
