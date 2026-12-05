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
 * pixels. Here, two buffers. The three lists are disjoint and no offset
 * appears twice (checked 2026-12-05: 5197 + 5185 + 5210 = 15592 different
 * offsets), so every list entry is one screen pixel: val[] keeps the value
 * the original's page would show there (the last scr of its list). At the
 * start of a frame the back buffer equals val[] (see below); scr writes only
 * the entries whose value changes, and logs their entry numbers. After the
 * flip the other buffer gets the logged entries (val[] of them), so it
 * equals val[] too.
 *
 * Speed (2026-12-05 hardware report: one picture a second): the first
 * version read the lists (75 KB) and the background byte of every write
 * from ROM each scr. ROM through the SH2 is slow (sh/mixer.c rom_bench on
 * hardware: about 1.3 FRT counts a byte read in order), so one scr took
 * several VBlanks; the runner then asked for more 70 Hz steps the next
 * frame (they pile up) and it got slower and slower. Now init() turns the
 * three lists into one SDRAM table (part_work, sh/work.h): per write one
 * word, offset | background << 16 | font step << 24, so scr reads SDRAM in
 * order and nothing from ROM. And at most MAX_SCR scr calls run per frame
 * (AGENTS.md: steps run by frames get a cap, so a slow frame does not make
 * the next one slower; the A1200 port caps MNTSCRL at 3); at 60 Hz a frame
 * normally has 1 or 2 steps (70 / 60).
 * Second version (2026-12-05 hardware: X = 14000, a frame with two scr
 * calls over one VBlank): no full write log (5,200 SDRAM writes a scr) and
 * only changed pixels written (with val[] and a per-buffer copy cur[2][]).
 * Third version (2026-12-05 hardware: R = 8000..10000 with the flip wait,
 * S = 12500): no cur[] (two byte arrays read and written per entry), and
 * after the flip only the changed entries (the log) instead of a scan of
 * the whole lists; the font window moves by a pointer instead of copying
 * its 7,347 bytes each third scr (same bytes as the copy: every byte moves
 * one place left, READ2.PAS move(font[1],font[0],..)).
 */
#include "demo.h"
#include "video.h"
#include "work.h"
#ifdef PART_PROF
#include "frt.h"
#include "text.h"
#endif

#define DATA_HILLBACK 9         /* palette 768 + pixels 64000 */
#define DATA_O2       10        /* 31 lines x 640 */
#define DATA_POSI1    11        /* POS1..3.DAT as big-endian words */
#define FONT_W        237
#define FONT_H        31
#define FBUF_W        640
#define MAX_SCR       2         /* scr calls per frame (normally 1 or 2) */

static const u8 *pal, *bg, *o2;
static u8 fbuf[FBUF_W * FONT_H];
/* the font window: font = fwin + fpos; the move one byte left is fpos + 1
 * (the byte after the window is 0, as font[237*31] of the original after
 * the column copy). When fpos reaches FWIN_SLIDE the window is copied back
 * to the start. */
#define FONT_N      (FONT_W * FONT_H + 1)
#define FWIN_SLIDE  4096
static u8 fwin[FONT_N + FWIN_SLIDE];
static u32 fpos;
#define font        (fwin + fpos)
static u8 fpal[768], tmppal[768];
static u16 scp, sss, y, fp;
static int phase, fadeout, quit, armed, flip_pending;
/* in part_work: list[k] entries for POSk+1 (n_ent[k]); then val[] per
 * entry (all lists, entry index = place in the tables); then the log of
 * entry numbers written this frame (at most MAX_SCR lists) */
static u32 *list[3], n_ent[3];
static u8 *val;
static u16 *wlog;
static u32 n_log;
#ifdef PART_PROF
static u32 n_log_last;
static u16 t_scr, n_scr_chg;    /* the last scr: FRT counts, pixels changed */
#endif
#define SKIP 0xFFFFu            /* entry that only moves the font pointer */

/* POSn.DAT (count, offsets per font pixel) -> entries (see above) */
static u32 *make_list(const u16 *p, u32 *out)
{
    u32 *o = out, step = 0;
    for (u32 f = 0; f < FONT_W * FONT_H; f++, step++) {
        u16 count = *p++;
        while (count--) {
            u16 di = *p++;
            while (step > 255) {                 /* long run of empty pixels */
                *o++ = 255u << 24 | SKIP;
                step -= 255;
            }
            *o++ = step << 24 | (u32)bg[di] << 16 | di;
            step = 0;
        }
    }
    return o;
}

static void scr(void)                       /* READ2.PAS:56-91 */
{
#ifdef PART_PROF
    u16 ts = frt_read();
    u32 n0 = n_log;
#endif
    volatile u8 *fb = IMG_LINE(0);
    const u32 *e = list[sss], *end = e + n_ent[sss];
    u8 *vl = val + (u32)(e - list[0]);
    u16 *lg = wlog + n_log;
    const u8 *f = font;
    for (; e < end; e++, vl++) {            /* putrouts */
        u32 v = *e;
        f += v >> 24;
        u8 c = (u8)((v >> 16) + *f);        /* background + font value */
        if (c != *vl) {
            u32 di = v & 0xFFFF;
            if (di == SKIP)                 /* only moves f (val[] stays) */
                continue;
            *vl = c;
            fb[di] = c;
            *lg++ = (u16)(vl - val);
        }
    }
    n_log = (u32)(lg - wlog);
#ifdef PART_PROF
    t_scr = (u16)(frt_read() - ts);
    n_scr_chg = (u16)(n_log - n0);
#endif
    if (sss == 2) {
        if (++fpos == FWIN_SLIDE) {         /* move font[1] -> font[0] */
            u8 *d = fwin;
            for (u32 k = 0; k < FONT_N; k++)
                d[k] = d[FWIN_SLIDE + k];
            for (u32 k = FONT_N; k < FONT_N + FWIN_SLIDE; k++)
                d[k] = 0;
            fpos = 0;
        }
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
    u32 *w = part_work;
    for (int k = 0; k < 3; k++) {
        list[k] = w;
        w = make_list((const u16 *)demo_data(DATA_POSI1 + k, 0), w);
        n_ent[k] = (u32)(w - list[k]);
    }
    u32 n = (u32)(w - part_work);           /* entries of all lists */
    val = (u8 *)w;
    wlog = (u16 *)(((u32)(val + n) + 1) & ~1u);
    u32 nmax = n, lo = n_ent[0];            /* log: the two longest lists */
    for (int k = 1; k < 3; k++)
        if (n_ent[k] < lo) lo = n_ent[k];
    nmax -= lo;
    if ((u8 *)(wlog + nmax) > (u8 *)part_work + PART_WORK_BYTES)  /* too small */
        for (;;) video_set_border(255);
    for (u32 i = 0; i < n; i++) {           /* both buffers show the background */
        u32 di = part_work[i] & 0xFFFF;
        val[i] = di == SKIP ? 0 : bg[di];
    }
    n_log = 0;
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
    fpos = 0;
    for (u32 i = 0; i < FONT_N + FWIN_SLIDE; i++)
        fwin[i] = 0;
    for (int k = 0; k < 2; k++) {                            /* :123 */
        demo_draw_picture(bg);
        video_set_border(0);
        video_flip();
    }
    phase = 0; y = 0; sss = 0; scp = 0; fp = 0;
    fadeout = quit = armed = flip_pending = 0;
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
#ifdef PART_PROF
    u16 t0 = frt_read(), tw = t0;
#endif
    if (flip_pending) {
        video_flip_wait();
        flip_pending = 0;
#ifdef PART_PROF
        tw = frt_read();
#endif
        /* the other buffer is now the back buffer: it lacks the entries
         * the last frame changed (the log); after this it equals val[] */
        volatile u8 *fb = IMG_LINE(0);
        const u32 *all = list[0];
        for (u32 i = 0; i < n_log; i++) {
            u32 k = wlog[i];
            fb[all[k] & 0xFFFF] = val[k];
        }
    }
#ifdef PART_PROF
    n_log_last = n_log;
#endif
    n_log = 0;
#ifdef PART_PROF
    u16 t1 = frt_read();
#endif
    int done = 0;
    if (steps70 > MAX_SCR)
        steps70 = MAX_SCR;
    for (u32 s = 0; s < steps70 && !done; s++)
        done = step();
#ifdef PART_PROF
    /* FRT counts (1.39 us, 12000 = 1 VBlank): W the flip wait, R the last
     * frame's changes into this buffer, S the steps (scr), X the worst S;
     * C pixels changed the last frame */
    static u16 smax;
    u16 t2 = frt_read();
    if ((u16)(t2 - t1) > smax) smax = (u16)(t2 - t1);
    char buf[48], *q = buf;
    q = text_str(q, "W"); q = text_udec(q, (u16)(tw - t0), 5);
    q = text_str(q, " R"); q = text_udec(q, (u16)(t1 - tw), 5);
    q = text_str(q, " S"); q = text_udec(q, (u16)(t2 - t1), 5);
    text_draw(4, 2, buf);
    /* a line holds 26 characters (text.c, 12 pixels each): 4 fields of 6
     * do not fit (2026-12-05 hardware: X lost its last digit) */
    q = buf;
    q = text_str(q, "X"); q = text_udec(q, smax, 5);
    q = text_str(q, " C"); q = text_udec(q, n_log_last, 5);
    text_draw(4, 2 + TEXT_CH, buf);
    q = buf;
    q = text_str(q, "T"); q = text_udec(q, t_scr, 5);
    q = text_str(q, " K"); q = text_udec(q, n_scr_chg, 5);
    text_draw(4, 2 + 2 * TEXT_CH, buf);
#ifdef PART_BENCH
    /* where the scr time goes (PART_BENCH builds only, after the steps):
     * A read list 0's entries (u32, SDRAM, in order), B A + the font byte
     * and val[] byte of each entry (scr without the writes), V the same
     * entries read through the cache-through alias (0x2xxxxxxx) */
    {
        static volatile u32 sink;
        const u32 *e = list[0], *end = e + n_ent[0];
        u32 sum = 0;
        u16 a0 = frt_read();
        for (const u32 *p = e; p < end; p++)
            sum += *p;
        u16 a1 = frt_read();
        const u8 *f = font, *vl = val;
        u32 diff = 0;
        for (const u32 *p = e; p < end; p++, vl++) {
            u32 v = *p;
            f += v >> 24;
            diff += (u8)((v >> 16) + *f) != *vl;
        }
        u16 a2 = frt_read();
        for (const volatile u32 *p = CACHE_THROUGH(e); p < (const u32 *)CACHE_THROUGH(end); p++)
            sum += *p;
        u16 a3 = frt_read();
        sink = sum + diff;
        q = buf;
        q = text_str(q, "A"); q = text_udec(q, (u16)(a1 - a0), 5);
        q = text_str(q, " B"); q = text_udec(q, (u16)(a2 - a1), 5);
        q = text_str(q, " V"); q = text_udec(q, (u16)(a3 - a2), 5);
        text_draw(4, 2 + 3 * TEXT_CH, buf);
    }
#endif
#endif
    demo_dac_upload();
#ifdef PART_PROF
    {   /* overlay colours 1, 2 readable: the part's palette has them dark
         * (2026-12-05 hardware: no text seen). Measurement build only. */
        static const u16 tp[2] = { COLOR(31, 31, 31), COLOR(2, 2, 2) };
        video_set_palette(tp, 1, 2);
    }
#endif
    video_flip_request();
    flip_pending = 1;
    return done;
}
