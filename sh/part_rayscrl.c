/*
 * RAYSCRL: the text scroller over the water ("Peilipalloscroll").
 * Original: reference/SecondReality/WATER/DEMO.PAS (RAYSCRL.EXE, RAYT.BAT)
 * with ROUTINES.ASM putrouts1; data BKG.CLX (background, BKR.PAS),
 * MIEKKA.SCI (palette + the text 400 x 34, MIEK.PAS), WAT1..3.DAT (the
 * mapping, T1..T3.PAS). C++ version: Parts/WATER/Water.cpp ("C++:"), same
 * data bytes. 320x200 as the original (mode 13h, DEMO.PAS:90-92).
 *
 * The text window (fbuf) is 158 x 34. WATn.DAT lists, for each of its
 * 158*34 pixels in turn, a word count and that many screen offsets;
 * putrouts1 (ROUTINES.ASM:202-230) writes the fbuf value there, or the
 * background where the value is 0. scr(0), (1), (2) use WAT1, WAT2, WAT3.
 *
 * DEMO.PAS, step by step (each "waitr" = one 70 Hz step here):
 *   :98-103  wait while dis_musplus() < 0; co = the order then (cx of the
 *            DIS call = np_ord, DIS/DISINT.ASM:242-282)
 *   :107-116 fbuf = 0; palette from MIEKKA; DAC black; background on the
 *            screen; tmppal = palette, pal = 0
 *   :117-132 127 waitr (y = 0..126; C++ 126): on odd y for every colour
 *            DAC = pal, then "for pf := 0 to 3" one step up: pf = 3 is the
 *            next colour's red, so red moves up to two steps per pass (the
 *            C++ version has 0..2; the original is followed, pal has 769
 *            bytes, :37). scr(sss) each waitr (fbuf is still 0: background)
 *   :135-143 wait until the order is not co and the row >= 16 (no waitr)
 *   :149-189 sss = scp = 0, tmppal = 0; each waitr: dis_musplus() = -11
 *            starts the fade out (fp to 64, then quit; same pf 0..3 loop
 *            down); scr(sss); after scr(2): fbuf moves one byte left and
 *            the next text column goes to fbuf[158 + x*158] (x = 0..33, so
 *            the first byte of the next line, which the next move puts at
 *            the end of line x); scp up to 390.
 * Music waits "reached or passed" (AGENTS.md): -11 as "> -12"; the start
 * waits are states (musplus >= 0, order / row) and are kept as they are.
 * The C++ version waits while getPlusFlags() <= 0 (C++:83), the original
 * while < 0 (dx, DIS/DISC.ASM:102-112); the original is followed.
 *
 * Speed and screen as MNTSCRL (sh/part_mntscrl.c, 2026-12-05): init()
 * turns WAT1..3 into SDRAM tables (part_work), one word per write: offset |
 * background << 16 | text step << 24; at most MAX_SCR scr calls a frame.
 * The other buffer gets the last frame's scr calls again after the flip
 * (same tables, the fbuf each call used: fbuf only changes after scr(2),
 * so the old fbuf is kept for a call made before that change).
 */
#include "demo.h"
#include "video.h"
#include "work.h"
#ifdef PART_PROF
#include "frt.h"
#include "text.h"
#endif

#define DATA_BKG      14        /* palette 768 (not used) + pixels 64000 */
#define DATA_MIEKKA   15        /* palette 768 + 400 x 34 */
#define DATA_WAT1     16        /* WAT1..3.DAT as big-endian words */
#define FB_W          158
#define FB_H          34
#define FONT_W        400
#define MAX_SCR       2         /* scr calls per frame (normally 1 or 2) */
#define SKIP          0xFFFFu

static const u8 *bg, *mpal, *mfont;
static u8 fbuf[FB_W * FB_H + 1], fbuf_old[FB_W * FB_H + 1];
static u8 pal[769], tmppal[769];
static u16 scp, sss, y, fp;
static u32 co;
static int phase, fadeout, quit, armed, flip_pending;
static u32 *list[3], n_ent[3];
/* scr calls of the last frame, for the other buffer: list number, and
 * whether the fbuf it used has since changed (then fbuf_old) */
static u8 done_k[MAX_SCR], done_old[MAX_SCR];
static int n_done;

static u32 *make_list(const u16 *p, u32 *out)
{
    u32 *o = out, step = 0;
    for (u32 f = 0; f < FB_W * FB_H; f++, step++) {
        u16 count = *p++;
        while (count--) {
            u16 di = *p++;
            while (step > 255) {
                *o++ = 255u << 24 | SKIP;
                step -= 255;
            }
            *o++ = step << 24 | (u32)bg[di] << 16 | di;
            step = 0;
        }
    }
    return o;
}

static void putrouts1(int k, const u8 *fb_src)   /* ROUTINES.ASM:202-230 */
{
    volatile u8 *fb = IMG_LINE(0);
    const u32 *e = list[k], *end = e + n_ent[k];
    const u8 *f = fb_src;
    for (; e < end; e++) {
        u32 v = *e;
        f += v >> 24;
        u32 di = v & 0xFFFF;
        if (di == SKIP)
            continue;
        u8 c = *f;
        fb[di] = c ? c : (u8)(v >> 16);
    }
}

static void scr(void)
{
    putrouts1(sss, fbuf);
    if (n_done < MAX_SCR) {
        done_k[n_done] = (u8)sss;
        done_old[n_done] = 0;
        n_done++;
    }
}

/* fbuf changes (:183-185): calls so far this frame used the old fbuf */
static void move_text(void)
{
    for (int i = 0; i <= FB_W * FB_H; i++)
        fbuf_old[i] = fbuf[i];
    for (int i = 0; i < n_done; i++)
        done_old[i] = 1;
    for (int i = 0; i < FB_W * FB_H; i++)            /* move(fbuf[1],fbuf,..) */
        fbuf[i] = fbuf[i + 1];
    for (int x = 0; x < FB_H; x++)
        fbuf[FB_W + x * FB_W] = mfont[x * FONT_W + scp];
    if (scp < 390)
        scp++;
}

static void pal_pass(int up)          /* :122-126 / :171-175, pf = 0..3 */
{
    for (int x = 0; x < 256; x++) {
        demo_dac[x * 3 + 0] = pal[x * 3 + 0];
        demo_dac[x * 3 + 1] = pal[x * 3 + 1];
        demo_dac[x * 3 + 2] = pal[x * 3 + 2];
        for (int pf = 0; pf <= 3; pf++) {
            int i = x * 3 + pf;
            if (up) { if (pal[i] < tmppal[i]) pal[i]++; }
            else    { if (pal[i] > tmppal[i]) pal[i]--; }
        }
    }
}

void rayscrl_init(void)
{
    bg = demo_data(DATA_BKG, 0) + 768;
    mpal = demo_data(DATA_MIEKKA, 0);
    mfont = mpal + 768;
    u32 *w = part_work;
    for (int k = 0; k < 3; k++) {
        list[k] = w;
        w = make_list((const u16 *)demo_data(DATA_WAT1 + k, 0), w);
        n_ent[k] = (u32)(w - list[k]);
    }
    if ((u32)(w - part_work) > PART_WORK_BYTES / 4)   /* too big: stop */
        for (;;) video_set_border(255);
    for (int i = 0; i <= FB_W * FB_H; i++)
        fbuf[i] = 0;
    for (int i = 0; i < 768; i++) {
        demo_dac[i] = 0;
        tmppal[i] = mpal[i];                         /* :115-116 */
        pal[i] = 0;
    }
    pal[768] = tmppal[768] = 0;
    demo_dac_upload();
    for (int k = 0; k < 2; k++) {
        demo_draw_picture(bg);
        video_set_border(0);
        video_flip();
    }
    phase = 0; y = 0; sss = 0; scp = 0; fp = 0;
    fadeout = quit = armed = flip_pending = 0;
    n_done = 0;
}

static int step(void)
{
    switch (phase) {
    case 0:                                          /* :98-103 */
        if (demo_musplus() < 0)
            return 0;
        co = demo_mus_pos() >> 8;
        phase = 1; y = 0;
        /* the picture was set in init (:107-116 need no waitr) */
        /* fall through */
    case 1:                                          /* :117-132 */
        if (y & 1)
            pal_pass(1);
        scr();
        sss = sss == 2 ? 0 : sss + 1;
        if (++y > 63 * 2)
            phase = 2;
        return 0;
    case 2: {                                        /* :135-143 */
        u32 p = demo_mus_pos();
        if ((p >> 8) == co || (p & 0xFF) < 16)
            return 0;
        sss = 0; scp = 0;                            /* :149-154 */
        for (int i = 0; i <= 768; i++) tmppal[i] = 0;
        phase = 3;
    }   /* fall through */
    default:                                         /* :155-189 */
        if (demo_musplus_reached(&armed, -12))       /* = -11 */
            fadeout = 1;
        if (fadeout) {
            if (fp == 64) quit = 1; else fp++;
            pal_pass(0);
        }
        scr();
        if (sss == 2) {
            sss = 0;
            move_text();
        } else
            sss++;
        return quit;
    }
}

int rayscrl_frame(u32 steps70)
{
#ifdef PART_PROF
    u16 t0 = frt_read();
#endif
    if (flip_pending) {
        video_flip_wait();
        flip_pending = 0;
        /* the other buffer missed the last frame's scr calls */
        for (int i = 0; i < n_done; i++)
            putrouts1(done_k[i], done_old[i] ? fbuf_old : fbuf);
        n_done = 0;
    }
#ifdef PART_PROF
    u16 t1 = frt_read();
#endif
    int done = 0;
    if (steps70 > MAX_SCR)
        steps70 = MAX_SCR;
    for (u32 s = 0; s < steps70 && !done; s++)
        done = step();
#ifdef PART_PROF
    /* FRT counts (12000 = 1 VBlank): R the other buffer's copy (with the
     * flip wait), S the steps, X worst S */
    static u16 smax;
    u16 t2 = frt_read();
    if ((u16)(t2 - t1) > smax) smax = (u16)(t2 - t1);
    char buf[40], *q = buf;
    q = text_str(q, "R"); q = text_udec(q, (u16)(t1 - t0), 5);
    q = text_str(q, " S"); q = text_udec(q, (u16)(t2 - t1), 5);
    q = text_str(q, " X"); q = text_udec(q, smax, 5);
    text_draw(4, 2, buf);
    /* phase, music order:row, musplus + 32, fade step */
    q = buf;
    q = text_str(q, "P"); q = text_udec(q, (u32)phase, 1);
    q = text_str(q, " O"); q = text_udec(q, demo_mus_pos() >> 8, 3);
    q = text_str(q, " R"); q = text_udec(q, demo_mus_pos() & 0xFF, 2);
    q = text_str(q, " M"); q = text_udec(q, (u32)(demo_musplus() + 32), 2);
    q = text_str(q, " F"); q = text_udec(q, fp, 2);
    text_draw(4, 12, buf);
#endif
    demo_dac_upload();
#ifdef PART_PROF
    {   /* overlay colours 1, 2 readable (measurement build only) */
        static const u16 tp[2] = { COLOR(31, 31, 31), COLOR(2, 2, 2) };
        video_set_palette(tp, 1, 2);
    }
#endif
    video_flip_request();
    flip_pending = 1;
    return done;
}
