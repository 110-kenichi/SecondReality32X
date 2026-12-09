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
 * Speed and screen as MNTSCRL (sh/part_mntscrl.c; 2026-12-05 user:
 * "MNTSCRL はこれで完了。同じ仕組みを RAYSCRL に入れて"). init() turns
 * WAT1..3 into SDRAM tables (part_work): per list k and text pixel f,
 * off[k][f] = its first entry, ent[e] = screen offset | background << 16
 * (colour 0 as ZERO_IDX). The three lists are
 * disjoint and no offset appears twice (checked 2026-12-05: 6176 + 6145
 * + 8537 = 20858 different offsets), so the order of the writes does not
 * matter. Each list runs once in three steps, and the text moves once in
 * three steps (after scr(2)), so between two runs of a list the text
 * moved once (none in the fade in, :117-132, fbuf is 0): scr(k) draws
 * only the entries of the text pixels that move changed. The move marks
 * them in chgb[] (a bit a pixel: new[f] = old[f + 1], so f with old[f]
 * != old[f + 1], and the 33 pixels the new column goes to). Each text
 * pixel drawn is logged once (list, pixel); after the flip the other
 * buffer gets those pixels with the value the page shows: the window now
 * for lists that ran since the last move, else the window before it
 * (prevwin, copied by the marking). A full log redraws the whole list the
 * same way. (2026-12-05 hardware, entry numbers logged and each entry's
 * value kept in ent: X 13031 where the hilt is largest, T 6272 for 2220
 * entries.) fbuf moves by a pointer
 * (fwin + fpos) instead of a copy. At most MAX_SCR scr calls a frame.
 * Two SH2s (sh/split.h): units of 32 text pixels (a chgb word) for scr
 * and the marking, of 32 log records for the replay; each CPU keeps its
 * own log. (2026-12-05 hardware, 76437a6, every entry scanned in chunks
 * of 128: X 11820 + R 2702, over one VBlank.)
 * Amiga port (src/m2/parts/water.c:50-118): it draws into fast RAM and
 * copies only the 32-pixel columns with list points to the planar screen;
 * the 32X frame buffer is chunky, so writing only the changed pixels
 * directly is less (as MNTSCRL, sh/part_mntscrl.c).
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
#include "mixer.h"
#endif

#define DATA_BKG      14        /* palette 768 (not used) + pixels 64000 */
#define DATA_MIEKKA   15        /* palette 768 + 400 x 34 */
#define DATA_WAT1     16        /* WAT1..3.DAT as big-endian words */
#define FB_W          158
#define FB_H          34
#define FONT_W        400
#define MAX_SCR       2         /* scr calls per frame (normally 1 or 2) */
#define NFP           (FB_W * FB_H)    /* text pixels */
#define NW            ((NFP + 31) / 32)  /* words of a text pixel bit set */
/* The 32X frame buffer ignores a byte write of 0x00 (ares
 * ares/md/m32x/bus-internal.cpp writeInternal: "8-bit 0x00 writes do not
 * go through"; measured 2026-12-05 in ares: a written 0 read back as the
 * old value, the text stayed where the background is colour 0). Colour 0
 * is drawn as ZERO_IDX instead, with colour 0's RGB (rayscrl_frame).
 * ZERO_IDX: the one colour index that neither BKG.CLX's pixels nor
 * MIEKKA.SCI's text use (counted from the data, 2026-12-05). Text values
 * are never 0 (putrouts1 draws the background for 0). */
#define ZERO_IDX      181

static const u8 *bg, *mpal, *mfont;
/* fbuf = fwin + fpos; the move one byte left (:183) is fpos + 1. The byte
 * after fbuf (read by the original's move, then overwritten by x = 33 of
 * :184) is not used. When fpos reaches FWIN_SLIDE, fbuf is copied back to
 * the start (at the start of a frame, see rayscrl_frame). */
#define FB_N        (FB_W * FB_H + 1)
#define FWIN_SLIDE  2048
static u8 fwin[FB_N + FWIN_SLIDE + MAX_SCR];
static u32 fpos;
#define fbuf        (fwin + fpos)
static u8 pal[769], tmppal[769];
static u16 scp, sss, y, fp;
static u32 co;
static int phase, fadeout, quit, armed, flip_pending;
static u32 *ent;                /* see above */
static u16 *off[3];             /* off[k][NFP] = the end of list k */
static u32 chgb[NW], has[3][NW];    /* bit 31 of word w = pixel 32 w */
/* bit of pixel f in its word: a table (the SH2 has no shift by a register
 * amount; sh/part_mntscrl.c) */
static u32 bitm[32];
#define ENT_DI(v)  ((v) & 0xFFFF)
#define ENT_BG(v)  ((u8)((v) >> 16))
/* a log record: text pixel f of list k */
#define REC(f, k)  ((u16)((f) | (k) << 13))
/* the window before the last move (copied by the marking) */
static u8 prevwin[NFP + 4] __attribute__((aligned(4)));
/* replay: sss at the end of the frame the logs are of (set by the master
 * before the job) */
static u32 rep_sss;
#ifndef LOAD_BE32               /* the SH2 is big-endian (a host test sets it) */
#define LOAD_BE32(p) (*(const u32 *)(p))
#endif
typedef struct {
    u16 *log;                   /* text pixels drawn this frame (REC) */
    u32 n, max;
    u8 full;                    /* bits: lists to copy whole (log full) */
} wlog_t;
static wlog_t wl[2];            /* [0] master, [1] slave */
static u32 gen;                 /* replays done (see rayscrl_slave) */
static u32 gen_seen;            /* the slave's: the gen its log is of */
#define CT(x) SPLIT_CT(x)
#ifdef PART_PROF
static u32 n_log_last;
static u16 t_mark;                      /* the last marking */
static u16 t_scr, t_own, n_scr_chg;     /* the last scr: all, the master's
                                         * own chunks, its changes */
static u32 s_scr_v, s_scr_z, s_chg;     /* the slave's last scr: FRT counts,
                                         * first word it took, changes */
#endif

/* the entries of text pixel f of list k: putrouts1's value, the text fv
 * or the background where it is 0 */
static inline void draw_pixel(u32 f, u32 k, u8 fv, volatile u8 *fb)
{
    u32 e = off[k][f], e1 = off[k][f + 1];
    if (fv)
        for (; e < e1; e++)
            fb[ENT_DI(ent[e])] = fv;
    else
        for (; e < e1; e++) {
            u32 v = ent[e];
            fb[ENT_DI(v)] = ENT_BG(v);
        }
}

/* text pixel word wi of list k: the moved pixels that list k maps, each
 * drawn and logged once */
static RAMCODE u16 *scr_word(u32 wi, u32 k, const u8 *fnt, u16 *lg,
                             wlog_t *L, volatile u8 *fb)
{
    u32 f = wi * 32;
    u32 m = chgb[wi] & has[k][wi];
    while (m) {
        while (!(m & 0xFF000000u)) { m <<= 8; f += 8; }
        if (m & 0x80000000u) {
            draw_pixel(f, k, fnt[f], fb);
            if (lg < L->log + L->max)
                *lg++ = REC(f, k);
            else
                L->full |= (u8)(1 << k);
        }
        m <<= 1;
        f++;
    }
    return lg;
}

/* the CPU's words of list k (sh/split.h); the master returns the first
 * word it did not take */
static RAMCODE u32 scr_half(int cpu, u32 tag, u32 k, const u8 *fnt)
{
    wlog_t *L = &wl[cpu];
    volatile u8 *fb = IMG_LINE(0);
    u16 *lg = L->log + L->n;
    u32 w = SPLIT(cpu, tag, NW, lg = scr_word(u, k, fnt, lg, L, fb),
                  L->n = (u32)(lg - L->log));
    L->n = (u32)(lg - L->log);
    return w;
}

/* the marking for the move: bits of text pixels 32 wi.. of fbuf p that
 * the move changes (new[f] = old[f + 1]; old[NFP] is the byte after the
 * window), the new column's pixels not included */
static RAMCODE u32 mark_word(const u8 *p, u32 wi)
{
    u32 f = wi * 32, f1 = f + 32 < NFP ? f + 32 : NFP, m = 0;
    for (u32 i = f; i < f1; i++)            /* the window before the move */
        prevwin[i] = p[i];
    for (; f < f1 && ((u32)(p + f) & 3); f++)
        if (p[f] != p[f + 1]) m |= bitm[f & 31];
    for (; f + 4 <= f1; f += 4) {
        u32 w = LOAD_BE32(p + f);
        u32 x = w ^ (w << 8 | p[f + 4]);
        if (x) {
            if (x & 0xFF000000u) m |= bitm[f & 31];
            if (x & 0x00FF0000u) m |= bitm[(f + 1) & 31];
            if (x & 0x0000FF00u) m |= bitm[(f + 2) & 31];
            if (x & 0x000000FFu) m |= bitm[(f + 3) & 31];
        }
    }
    for (; f < f1; f++)
        if (p[f] != p[f + 1]) m |= bitm[f & 31];
    return m;
}

static void scr(void)
{
#ifdef PART_PROF
    u16 ts = frt_read();
    u32 n0 = wl[0].n;
#endif
    u32 k = sss;
    split_post(JOB_RAY_SCR, k | (gen & 0xFFFF) << 16, fbuf, NW);
    u32 w = scr_half(0, 0, k, fbuf);
#ifdef PART_PROF
    t_own = (u16)(frt_read() - ts);
#endif
    wlog_t *L = &wl[0];
    u16 *lg = L->log + L->n;
    SPLIT_REST(w, NW, lg = scr_word(u, k, fbuf, lg, L, IMG_LINE(0)));
    L->n = (u32)(lg - L->log);
#ifdef PART_PROF
    t_scr = (u16)(frt_read() - ts);
    n_scr_chg = (u16)(wl[0].n - n0);
#endif
}

/* the text value list k's page shows at pixel f at the end of a frame:
 * lists >= sss last ran before the last move (each list runs once between
 * moves, and a move follows scr(2)) */
static inline u8 page_fv(u32 f, u32 k, u32 ss, const u8 *cur)
{
    return k >= ss ? prevwin[f] : cur[f];
}

/* after the flip: the other buffer gets the pixels the last frame drew,
 * with the values the page shows (both logs); unit u: 32 records of log 0
 * (u < U0), then log 1 */
static RAMCODE void replay_unit(u32 u, u32 n0, u32 n1, u32 ss,
                                const u8 *cur)
{
    volatile u8 *fb = IMG_LINE(0);
    u32 U0 = (n0 + 31) / 32, i, e;
    const u16 *l;
    if (u < U0) {
        l = wl[0].log; i = u * 32; e = n0;
    } else {
        l = wl[1].log; i = (u - U0) * 32; e = n1;
    }
    u32 i1 = i + 32 < e ? i + 32 : e;
    for (; i < i1; i++) {
        u32 r = l[i], f = r & 0x1FFF, k = r >> 13;
        draw_pixel(f, k, page_fv(f, k, ss, cur), fb);
    }
}

static u32 replay_units(u32 n0, u32 n1)
{
    return (n0 + 31) / 32 + (n1 + 31) / 32;
}

/* jobs for the slave (sh/slave.c), seq = the job's number. SCR: a = list
 * | gen << 16, b = fbuf; REPLAY: a = n0 | n1 << 16 (the logs), b = fbuf,
 * rep_sss; MARK: b = fbuf. gen counts
 * the replays: the first SCR of a new one clears the slave's log (the
 * master took n1 and full before it). */
RAMCODE void rayscrl_slave(u32 kind, u32 a, const void *b, u32 seq)
{
    u32 tag = SPLIT_SLAVE_TAG(seq);
    cache_purge();      /* what the master wrote before the job */
    if (kind == JOB_RAY_SCR) {
        if ((a >> 16) != gen_seen) {
            gen_seen = a >> 16;
            wl[1].n = 0;
            wl[1].full = 0;
        }
#ifdef PART_PROF
        u32 n0 = wl[1].n;
        u16 t0 = frt_read();
#endif
        u32 w = scr_half(1, tag, a & 0xFF, (const u8 *)b);
        (void)w;
#ifdef PART_PROF
        s_scr_v = (u16)(frt_read() - t0);
        s_scr_z = w;
        s_chg = wl[1].n - n0;
#endif
    } else if (kind == JOB_RAY_REPLAY) {
        /* rep_sss: written by the master before each replay; read past
         * the cache (2026-12-09, user instruction: a value the master
         * writes, read at the job's entry, as U2's job_kind) */
        u32 n0 = a & 0xFFFF, n1 = a >> 16, ss = CT(rep_sss);
        const u8 *cur = (const u8 *)b;
        SPLIT(1, tag, replay_units(n0, n1), replay_unit(u, n0, n1, ss, cur), );
    } else if (kind == JOB_RAY_MARK) {
        const u8 *p = (const u8 *)b;
        SPLIT(1, tag, NW, chgb[u] = mark_word(p, u), );
    }
}

/* :183-185 */
static void move_text(void)
{
#ifdef PART_PROF
    u16 tm = frt_read();
#endif
    split_post(JOB_RAY_MARK, 0, fbuf, NW);
    const u8 *p = fbuf;
    u32 w = SPLIT(0, 0, NW, chgb[u] = mark_word(p, u), );
    SPLIT_REST(w, NW, chgb[u] = mark_word(p, u));
    for (int x = 0; x < FB_H - 1; x++) {    /* the new column's pixels */
        u32 f = (u32)(FB_W + x * FB_W);
        ((volatile u32 *)CACHE_THROUGH(chgb))[f >> 5] |= bitm[f & 31];
    }
#ifdef PART_PROF
    t_mark = (u16)(frt_read() - tm);
#endif
    fpos++;                                         /* move(fbuf[1],fbuf,..) */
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
    for (int i = 0; i < 32; i++)
        bitm[i] = 0x80000000u >> i;
    u32 n = 0;                              /* entries of all lists */
    for (int k = 0; k < 3; k++) {
        const u16 *p = (const u16 *)demo_data(DATA_WAT1 + k, 0);
        for (u32 f = 0; f < NFP; f++) {
            u16 cnt = *p++;
            n += cnt;
            p += cnt;
        }
    }
    u8 *wp = (u8 *)part_work, *wend = wp + PART_WORK_BYTES;
    ent = (u32 *)wp;
    wp += n * 4;
    for (int k = 0; k < 3; k++) {
        off[k] = (u16 *)wp;
        wp += ((NFP + 1) * 2 + 3) & ~3u;
    }
    if (wp + 2048 > wend)                   /* too small: stop */
        for (;;) video_set_border(255);
    u32 e = 0;
    for (int k = 0; k < 3; k++) {
        const u16 *p = (const u16 *)demo_data(DATA_WAT1 + k, 0);
        for (u32 i = 0; i < NW; i++)
            has[k][i] = 0;
        for (u32 f = 0; f < NFP; f++) {
            u16 cnt = *p++;
            off[k][f] = (u16)e;
            if (cnt)
                has[k][f >> 5] |= bitm[f & 31];
            while (cnt--) {                 /* both buffers: the background */
                u16 di = *p++;
                u32 b8 = bg[di] ? bg[di] : ZERO_IDX;
                ent[e++] = di | b8 << 16;
            }
        }
        off[k][NFP] = (u16)e;
    }
    u32 lmax = (u32)(wend - wp) / 4;        /* entries per CPU log */
    for (int c = 0; c < 2; c++) {
        wl[c].log = (u16 *)wp + c * lmax;
        wl[c].max = lmax;
        wl[c].n = 0;
        wl[c].full = 0;
    }
    for (u32 i = 0; i < NW; i++)
        chgb[i] = 0;
    gen = 0;
    gen_seen = 0;                           /* (before JOB_PURGE) */
    fpos = 0;
    for (u32 i = 0; i < sizeof fwin; i++)
        fwin[i] = 0;
    for (u32 i = 0; i < sizeof prevwin; i++)
        prevwin[i] = 0;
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
    job_post(JOB_PURGE, 0, 0);              /* the slave drops old lines */
    job_wait();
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
    u16 t0 = frt_read(), tw = t0;
#endif
    if (flip_pending) {
        video_flip_wait();
        flip_pending = 0;
#ifdef PART_PROF
        tw = frt_read();
#endif
        /* the other buffer is now the back buffer: it lacks the entries
         * the last frame changed; after this it equals the page */
        u32 n0 = wl[0].n, n1 = CT(wl[1].n);
        u8 full = wl[0].full | *(volatile u8 *)CACHE_THROUGH(&wl[1].full);
#ifdef PART_PROF
        n_log_last = n0 + n1;
#endif
        u32 nu = replay_units(n0, n1), ss = sss;
        const u8 *cur = fbuf;
        rep_sss = ss;
        split_post(JOB_RAY_REPLAY, n0 | n1 << 16, cur, nu);
        u32 w = SPLIT(0, 0, nu, replay_unit(u, n0, n1, ss, cur), );
        SPLIT_REST(w, nu, replay_unit(u, n0, n1, ss, cur));
        volatile u8 *fb = IMG_LINE(0);
        for (u32 k = 0; k < 3; k++) {       /* a log was full: whole lists */
            if (!(full & (1 << k)))
                continue;
            for (u32 f = 0; f < NFP; f++)
                draw_pixel(f, k, page_fv(f, k, ss, cur), fb);
        }
        wl[0].n = 0;                        /* (the slave clears its own at */
        wl[0].full = 0;                     /* the next gen) */
        gen++;
    }
    if (fpos >= FWIN_SLIDE) {               /* fbuf back to the start */
        u8 *d = fwin;
        for (u32 k = 0; k < FB_N; k++)
            d[k] = d[fpos + k];
        for (u32 k = FB_N; k < sizeof fwin; k++)
            d[k] = 0;
        fpos = 0;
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
    /* FRT counts (12000 = 1 VBlank): W the flip wait, R the other buffer's
     * changes, S the steps, X worst S; C pixels changed the last frame */
    static u16 smax;
    u16 t2 = frt_read();
    if ((u16)(t2 - t1) > smax) smax = (u16)(t2 - t1);
    char buf[40], *q = buf;
    q = text_str(q, "W"); q = text_udec(q, (u16)(tw - t0), 5);
    q = text_str(q, " R"); q = text_udec(q, (u16)(t1 - tw), 5);
    q = text_str(q, " S"); q = text_udec(q, (u16)(t2 - t1), 5);
    text_draw(4, 2, buf);   /* 26 characters a line: X on the third line */
    /* phase, music order:row, musplus + 32, fade step */
    q = buf;
    q = text_str(q, "P"); q = text_udec(q, (u32)phase, 1);
    q = text_str(q, " O"); q = text_udec(q, demo_mus_pos() >> 8, 3);
    q = text_str(q, " R"); q = text_udec(q, demo_mus_pos() & 0xFF, 2);
    q = text_str(q, " M"); q = text_udec(q, (u32)(demo_musplus() + 32), 2);
    q = text_str(q, " F"); q = text_udec(q, fp, 2);
    text_draw(4, 2 + TEXT_CH, buf);
    q = buf;
    q = text_str(q, "X"); q = text_udec(q, smax, 5);
    q = text_str(q, " C"); q = text_udec(q, n_log_last, 5);
    q = text_str(q, " M"); q = text_udec(q, t_mark, 5);
    text_draw(4, 2 + 2 * TEXT_CH, buf);
    /* the last scr: T all, P the master's own chunks, V the slave's */
    q = buf;
    q = text_str(q, "T"); q = text_udec(q, t_scr, 5);
    q = text_str(q, " P"); q = text_udec(q, t_own, 5);
    q = text_str(q, " V"); q = text_udec(q, CT(s_scr_v), 5);
    text_draw(4, 2 + 3 * TEXT_CH, buf);
    /* K, L changes of the master / the slave in it, Z the first chunk the
     * slave took (of NW = 168), F buffers the mixer's interrupt had to mix */
    q = buf;
    q = text_str(q, "K"); q = text_udec(q, n_scr_chg, 4);
    q = text_str(q, " L"); q = text_udec(q, CT(s_chg), 4);
    q = text_str(q, " Z"); q = text_udec(q, CT(s_scr_z), 3);
    q = text_str(q, " F"); q = text_udec(q, SHARED->s_mix_late, 3);
    text_draw(4, 2 + 4 * TEXT_CH, buf);
#endif
    for (int i = 0; i < 3; i++)             /* ZERO_IDX shows colour 0 */
        demo_dac[ZERO_IDX * 3 + i] = demo_dac[i];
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
