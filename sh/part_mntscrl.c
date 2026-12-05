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
 * three lists into SDRAM tables (part_work, sh/work.h), so scr reads
 * nothing from ROM. And at most MAX_SCR scr calls run per frame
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
 * Fourth version (2026-12-05 hardware, build p8bench: one scr T = 5670
 * with K = 831 pixels changed; reading the list alone A = 1881, list +
 * font + val reads B = 4313, so 3/4 of scr is the pass over all 5,200
 * entries; a frame with two scr, S = 11517, + R 1629 is over one VBlank).
 * The pass is only needed where the font changed: between two scr of the
 * same list the font moved exactly once (scr(0), (1), (2), move), and the
 * move gives new[f] = old[f + 1] (+ the 31 column pixels). So at the move
 * the font pixels with old[f] != old[f + 1] are marked, and the next scr
 * of each list visits only the entries of those pixels (off[k][f] .. next).
 * The first scr of each list visits every entry (val[] = background then).
 * Fifth version (2026-12-05 hardware, 488002d: T = 5361 for K = 1783
 * changed pixels, about 3 counts = 96 cycles a pixel; R = 3001 for 3491):
 * the time is per visited entry now, and dis / bgv / val were three arrays
 * (three cache lines to fill for one entry; a line fill from SDRAM is
 * about 46 cycles, p8bench A). They are one word per entry now.
 * Sixth version (2026-12-05 hardware, 2a03f1b, four readings: T = 4606 ..
 * 6071 for K = 1096 .. 1876, so T ~ 2550 + 1.9 K): 2550 a scr went on
 * walking the changed-pixel list (all of it; each list maps only about a
 * quarter of the font pixels: POS1..3 1830, 1844, 1841 of 7347, counted
 * 2026-12-05). Now the changed pixels
 * are bits, ANDed 32 at a time with the bits of the pixels list k maps
 * (has[k]), and only those are visited.
 */
#include "demo.h"
#include "video.h"
#include "work.h"
#include "job.h"
#ifdef PART_PROF
#include "frt.h"
#include "text.h"
#include "shared.h"
#include "mixer.h"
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
 * to the start (at the start of a frame: chgb[] holds window places, so it
 * stays valid). */
#define FONT_N      (FONT_W * FONT_H + 1)
#define FWIN_SLIDE  4096
static u8 fwin[FONT_N + FWIN_SLIDE + 8];   /* + the 4-byte reads past it */
static u32 fpos;
#define font        (fwin + fpos)
static u8 fpal[768], tmppal[768];
static u16 scp, sss, y, fp;
static int phase, fadeout, quit, armed, flip_pending;
/* in part_work (see "Fourth version" above):
 *   ent[e]                  per entry e: screen offset (dis), background
 *                           there (bgv), the value the original's page
 *                           shows there (val);
 *                           entries in list order, font pixel order
 *   off[k][f]               first entry of list k for font pixel f
 *                           (off[k][FONT_W*FONT_H] = the end)
 *   chgb[] (static)         bit per font pixel: the last move changed it
 *   has[k][] (static)       bit per font pixel: list k has entries for it
 *   wl[c].log                entries CPU c wrote this frame (the rest of
 *                           part_work, half each) */
static u32 *ent;               /* dis | bgv << 16 | val << 24 (one word, see
                                 * "Fifth version") */
static u16 *off[3];
#define NW ((FONT_W * FONT_H + 31) / 32)   /* words of a font pixel bit set */
static u32 chgb[NW], has[3][NW];        /* bit 31 of word w = pixel 32 w */
/* bit of pixel f in its word: a table, as the SH2 has no shift by a
 * register amount (gcc calls __lshrsi3; 2026-12-05 hardware: the marking
 * at the move took about 4000 counts, S 12556 - 2 x T 4193) */
static u32 bitm[32];
#define ENT_DI(v)  ((v) & 0xFFFF)
#define ENT_VAL(v) ((v) >> 24)
/* Two SH2s (design doc, load sharing, 2026-12-05 user: "設計書を直して2つの
 * SH2 で分ける"). Font pixel words are taken one at a time: the master from
 * word 0 up, the slave from word NW-1 down, until they meet (cur_lo /
 * cur_hi below). A fixed half each (words 0..68 / 69..229, the entries
 * halved) was slower: the slave's PWM mixer interrupt (one buffer about
 * every VBlank) stops it for about 4400..4900 counts, and the master
 * waited for it (2026-12-05 hardware: P 1810 / V 6715 when the interrupt
 * came in the job; P 2297 / V 2546 / T 6971 when it came just before).
 * A word's entries are written by the CPU that takes it, which changes
 * from step to step, and the caches are not coherent: both CPUs purge
 * their whole cache at the start of each job (cache_purge), so a job
 * reads what the other CPU wrote in the jobs before it cached. Within a
 * job no data one CPU writes is read by the other (the claims aside,
 * which are cache-through). Before: ent[], chgb[], the logs and (on the
 * slave) the font read cache-through (2026-12-05 hardware: master alone
 * T 5957 for K 1661, 3.6 counts an entry; cached before, 97fe1a3, T 4193
 * for K 1566, 2.7; two CPUs T 3343 for 1962 = about twice one). Each CPU keeps its own log of the
 * entries it wrote. The replay after the flip (the logs of both, in
 * pieces of 32 entries) and the marking at the move (chgb[], a word each)
 * are shared the same way (2026-12-05 hardware: R 3652 and M 3133 on the
 * master alone, T 4296 with the mixer in the slave's job). */
typedef struct {
    u16 *log;                   /* entries written this frame */
    u32 n, max;
    u8 full;                    /* bits: lists to copy whole (log full) */
} wlog_t;
static wlog_t wl[2];            /* [0] master, [1] slave (only the slave
                                 * touches it after init) */
/* word claims, cache-through (CUR(x)), each tagged with the job number
 * (bits 31..16, the low 16 bits of job_post's number): the master takes
 * unit w after cur_lo = w + 1 if then cur_hi (of this job) > w; the slave
 * takes unit c after cur_hi = c if then cur_lo is of its job and <= c.
 * So never both (each reads the other's claim after writing its own).
 * The master does not wait for a slave that took nothing: when it took
 * every unit, any later claim of the slave fails, so the master goes on
 * (2026-12-05 hardware, 743ca46: T 6266 with P 3236, V 1980: the master
 * waited about 3000 counts for a slave that was in its mixer interrupt
 * when the job came, A 3430). When the slave took units, the master waits
 * for s_from (of this job: the slave did units s_from..n-1) and does the
 * unit both backed off from. A job the slave comes to late (a newer one
 * is posted) does nothing: its tags no longer match. */
static u32 cur_lo, cur_hi, s_from;
static u32 jtag;                            /* master: this job's tag << 16 */
#define CUR(x) (*(volatile u32 *)CACHE_THROUGH(&(x)))
#define CBU    ((volatile u32 *)CACHE_THROUGH(chgb))
#define TAG(v) ((v) & 0xFFFF0000u)
#define NUM(v) ((v) & 0xFFFFu)
/* units 0..n-1; DO runs with u = the unit. Master (tag 0 unused): the
 * value is the first unit it did not take. Slave (tag = its job's tag):
 * FIN runs after its units, before it reports s_from. */
#define SPLIT(cpu, tag, n, DO, FIN) ({                                  \
    u32 w_;                                                             \
    if ((cpu) == 0) {                                                   \
        for (w_ = 0; w_ < (n); w_++) {                                  \
            CUR(cur_lo) = jtag | (w_ + 1);                              \
            u32 h_ = CUR(cur_hi);                                       \
            if (TAG(h_) == jtag && w_ >= NUM(h_))                       \
                break;                                                  \
            { u32 u = w_; DO; }                                         \
        }                                                               \
    } else {                                                            \
        for (w_ = (n); w_ > 0; w_--) {                                  \
            u32 u = w_ - 1;                                             \
            CUR(cur_hi) = (tag) | u;                                    \
            u32 l_ = CUR(cur_lo);                                       \
            if (TAG(l_) != (tag) || u < NUM(l_))                        \
                break;                                                  \
            DO;                                                         \
        }                                                               \
        FIN;                                                            \
        CUR(s_from) = (tag) | w_;                                       \
    }                                                                   \
    w_; })
/* master, after its SPLIT returned w of n */
#define SPLIT_REST(w, n, DO) do {                                       \
    if ((w) < (n)) {                    /* the slave took units */      \
        u32 f_;                                                         \
        while (TAG(f_ = CUR(s_from)) != jtag)                           \
            ;                                                           \
        for (u32 u = (w); u < NUM(f_); u++) { DO; }                     \
    }                                                                   \
} while (0)
static void split_post(u32 kind, u32 a, const void *b, u32 n)
{
    jtag = (job_next() & 0xFFFF) << 16;
    CUR(cur_lo) = jtag;
    CUR(cur_hi) = jtag | n;
#ifndef MNT_ONE_CPU     /* measurement build: the master does every unit */
    job_post(kind, a, b);
#else
    (void)kind; (void)a; (void)b;
#endif
    cache_purge();      /* what the slave wrote in the jobs before */
}
static u8 ran;                  /* bits: lists that had their first pass */
static u32 gen;                 /* replays done (see mntscrl_slave) */
#ifdef PART_PROF
static u32 n_log_last;
static u16 t_scr, n_scr_chg;    /* the last scr: FRT counts, pixels changed
                                 * (the master's half) */
static u16 t_mark;              /* the last marking of changed pixels */
static u16 t_own;               /* the master's own half of the last scr */
static u32 s_chg;               /* entries the slave changed in its last scr
                                 * half (written by the slave; the master
                                 * reads it cache-through) */
#endif
#define NFP (FONT_W * FONT_H)   /* font pixels */
#ifndef LOAD_BE32               /* the SH2 is big-endian (a host test sets it) */
#define LOAD_BE32(p) (*(const u32 *)(p))
#endif

/* entry e: value from font pixel value fv (READ2.PAS putrouts:
 * background + font value) */
static inline u16 *put(u32 e, u8 fv, volatile u8 *fb, u16 *lg, wlog_t *L,
                       u32 k)
{
    u32 v = ent[e];
    u8 c = (u8)((v >> 16) + fv);
    if (c != ENT_VAL(v)) {
        ent[e] = (v & 0x00FFFFFFu) | (u32)c << 24;
        fb[ENT_DI(v)] = c;
        if (lg < L->log + L->max)
            *lg++ = (u16)e;
        else
            L->full |= (u8)(1 << k);
    }
    return lg;
}

/* font pixel word wi of list k: fnt = the font window, cb = chgb; first: every entry, else only the moved
 * font pixels that list k maps */
static RAMCODE u16 *scr_word(u32 wi, u32 k, const u8 *fnt,
                             const volatile u32 *cb, int first, u16 *lg,
                             wlog_t *L, volatile u8 *fb)
{
    const u16 *o = off[k];
    u32 f = wi * 32;
    if (first) {
        u32 f1 = f + 32 < NFP ? f + 32 : NFP;
        for (; f < f1; f++)
            for (u32 e = o[f]; e < o[f + 1]; e++)
                lg = put(e, fnt[f], fb, lg, L, k);
        return lg;
    }
    u32 m = cb[wi] & has[k][wi];
    while (m) {
        while (!(m & 0xFF000000u)) { m <<= 8; f += 8; }
        if (m & 0x80000000u) {
            u32 e = o[f], e1 = o[f + 1];
            u8 fv = fnt[f];
            for (; e < e1; e++)
                lg = put(e, fv, fb, lg, L, k);
        }
        m <<= 1;
        f++;
    }
    return lg;
}

/* the CPU's share of list k (SPLIT); the master returns the first word
 * it did not take */
static RAMCODE u32 scr_half(int cpu, u32 tag, u32 k, const u8 *fnt,
                            int first)
{
    wlog_t *L = &wl[cpu];
    volatile u8 *fb = IMG_LINE(0);
    u16 *lg = L->log + L->n;
    u32 w = SPLIT(cpu, tag, NW,
                  lg = scr_word(u, k, fnt, chgb, first, lg, L, fb),
                  L->n = (u32)(lg - L->log));
    L->n = (u32)(lg - L->log);
    return w;
}

/* after the flip: the other buffer gets the entries the last frame
 * changed (both logs); after this it equals val[] there. Unit u: 32
 * entries of log 0 (u < U0), then of log 1. */
static RAMCODE void replay_unit(u32 u, u32 n0, u32 n1)
{
    volatile u8 *fb = IMG_LINE(0);
    u32 U0 = (n0 + 31) / 32, i, e;
    const u16 *l;
    if (u < U0) {
        l = wl[0].log;
        i = u * 32; e = n0;
    } else {
        l = wl[1].log;
        i = (u - U0) * 32; e = n1;
    }
    u32 i1 = i + 32 < e ? i + 32 : e;
    for (; i < i1; i++) {
        u32 v = ent[l[i]];
        fb[ENT_DI(v)] = (u8)ENT_VAL(v);
    }
}

static u32 replay_units(u32 n0, u32 n1)
{
    return (n0 + 31) / 32 + (n1 + 31) / 32;
}

/* the marking for the move (see scr): bits of font pixels 32 wi.. of the
 * font window p that the move changes, the column pixels not included */
static RAMCODE u32 mark_word(const u8 *p, u32 wi)
{
    u32 f = wi * 32, f1 = f + 32 < NFP - 1 ? f + 32 : NFP - 1, m = 0;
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

/* jobs for the slave (sh/slave.c), seq = the job's number. SCR: a = list
 * | first << 8 | gen << 16, b = the font window (cache-through); REPLAY:
 * a = n0 | n1 << 16 (the logs); MARK: b = the font window
 * (cache-through). gen counts the replays: the first SCR of a new one
 * clears the slave's log (the master took n1 and full before it). */
#ifdef PART_PROF
static u32 s_scr_v, s_scr_i, s_scr_z;   /* the slave's last SCR job: FRT
                                         * counts, of them the mixer, first
                                         * word it took */
#endif
static u32 gen_seen;            /* the slave's: the gen its log is of */
RAMCODE void mntscrl_slave(u32 kind, u32 a, const void *b, u32 seq)
{
    u32 tag = (seq & 0xFFFF) << 16;
    cache_purge();      /* what the master wrote before the job */
    if (kind == JOB_MNT_SCR) {
        if ((a >> 16) != gen_seen) {
            gen_seen = a >> 16;
            wl[1].n = 0;
            wl[1].full = 0;
        }
#ifdef PART_PROF
        u32 n0 = wl[1].n, m0 = mixer_ticks_sum;
        u16 t0 = frt_read();
#endif
        u32 w = scr_half(1, tag, a & 0xFF, (const u8 *)b, (a >> 8) & 1);
        (void)w;
#ifdef PART_PROF
        s_scr_v = (u16)(frt_read() - t0);
        s_scr_i = mixer_ticks_sum - m0;
        s_scr_z = w;
        s_chg = wl[1].n - n0;
#endif
    } else if (kind == JOB_MNT_REPLAY) {
        u32 n0 = a & 0xFFFF, n1 = a >> 16;
        SPLIT(1, tag, replay_units(n0, n1), replay_unit(u, n0, n1), );
    } else if (kind == JOB_MNT_MARK) {
        const u8 *p = (const u8 *)b;
        SPLIT(1, tag, NW, chgb[u] = mark_word(p, u), );
    }
}

static void scr(void)                       /* READ2.PAS:56-91 */
{
#ifdef PART_PROF
    u16 ts = frt_read();
    u32 n0 = wl[0].n;
#endif
    u32 k = sss;
    int first = !(ran & (1 << k));
    ran |= (u8)(1 << k);
    split_post(JOB_MNT_SCR, k | (u32)first << 8 | (gen & 0xFFFF) << 16,
               font, NW);
    u32 w = scr_half(0, 0, k, font, first);
#ifdef PART_PROF
    t_own = (u16)(frt_read() - ts);
#endif
    {   /* the slave's units, and a word both backed off from */
        wlog_t *L = &wl[0];
        u16 *lg = L->log + L->n;
        SPLIT_REST(w, NW, lg = scr_word(u, k, font, chgb, first, lg, L,
                                        IMG_LINE(0)));
        L->n = (u32)(lg - L->log);
    }
#ifdef PART_PROF
    t_scr = (u16)(frt_read() - ts);
    n_scr_chg = (u16)(wl[0].n - n0);
#endif
    if (sss == 2) {
        /* font pixels the move changes: new[f] = old[f + 1], so f with
         * old[f] != old[f + 1] (f = 0..NFP-2; NFP-1 gets old[NFP] = 0 and
         * then the column copy), and the 31 column pixels. 4 bytes at a
         * time: w = old[f..f+3], (w << 8 | old[f+4]) = old[f+1..f+4]. */
#ifdef PART_PROF
        u16 tm = frt_read();
#endif
        split_post(JOB_MNT_MARK, 0, font, NW);
        const u8 *p = font;
        u32 w = SPLIT(0, 0, NW, chgb[u] = mark_word(p, u), );
        SPLIT_REST(w, NW, chgb[u] = mark_word(p, u));
        for (int r = 0; r < FONT_H; r++) {  /* the 31 column pixels */
            u32 f = (u32)(r * FONT_W + 236);
            CBU[f >> 5] |= bitm[f & 31];
        }
#ifdef PART_PROF
        t_mark = (u16)(frt_read() - tm);
#endif
        fpos++;                             /* move font[1] -> font[0] */
        for (int r = 0; r < FONT_H; r++)
            font[r * FONT_W + 236] = fbuf[r * FBUF_W + scp];
        if (scp < 639)
            scp++;
    }
    sss = sss == 2 ? 0 : sss + 1;
}

static void *take(u8 **w, u32 bytes)        /* part_work, 4-byte aligned */
{
    void *p = *w;
    *w += (bytes + 3) & ~3u;
    return p;
}

void mntscrl_init(void)
{
    pal = demo_data(DATA_HILLBACK, 0);
    bg = pal + 768;
    o2 = demo_data(DATA_O2, 0);
    u32 n = 0;                              /* entries of all lists */
    for (int k = 0; k < 3; k++) {
        const u16 *p = (const u16 *)demo_data(DATA_POSI1 + k, 0);
        for (u32 f = 0; f < NFP; f++) {
            u16 cnt = *p++;
            n += cnt;
            p += cnt;
        }
    }
    u8 *w = (u8 *)part_work;
    ent = take(&w, n * 4);
    for (int k = 0; k < 3; k++)
        off[k] = take(&w, (NFP + 1) * 2);
    u8 *wend = (u8 *)part_work + PART_WORK_BYTES;
    if (w + 4096 > wend)                    /* too small: stop */
        for (;;) video_set_border(255);
    u32 lmax = (u32)(wend - w) / 4;         /* entries per CPU log */
    for (int c = 0; c < 2; c++) {
        wl[c].log = (u16 *)w + c * lmax;
        wl[c].max = lmax;
        wl[c].n = 0;
        wl[c].full = 0;
    }
    u32 e = 0;
    for (int k = 0; k < 3; k++) {           /* POSn.DAT: count, offsets */
        const u16 *p = (const u16 *)demo_data(DATA_POSI1 + k, 0);
        for (u32 f = 0; f < NFP; f++) {
            off[k][f] = (u16)e;
            for (u16 cnt = *p++; cnt; cnt--, e++) {
                u16 di = *p++;
                u32 b = bg[di];             /* both buffers: the background */
                ent[e] = di | b << 16 | b << 24;
            }
        }
        off[k][NFP] = (u16)e;
        for (u32 i = 0; i < 32; i++)
            bitm[i] = 0x80000000u >> i;
        for (u32 i = 0; i < NW; i++)
            has[k][i] = 0;
        for (u32 f = 0; f < NFP; f++)
            if (off[k][f + 1] > off[k][f])
                has[k][f >> 5] |= bitm[f & 31];
    }
    gen = 0;
    gen_seen = 0;                           /* (before JOB_PURGE) */
    ran = 0;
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
    for (u32 i = 0; i < sizeof fwin; i++)
        fwin[i] = 0;
    for (int k = 0; k < 2; k++) {                            /* :123 */
        demo_draw_picture(bg);
        video_set_border(0);
        video_flip();
    }
    phase = 0; y = 0; sss = 0; scp = 0; fp = 0;
    fadeout = quit = armed = flip_pending = 0;
    job_post(JOB_PURGE, 0, 0);              /* the slave drops old lines */
    job_wait();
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
        u32 n0 = wl[0].n, n1 = CUR(wl[1].n);
        u8 full = wl[0].full | *(volatile u8 *)CACHE_THROUGH(&wl[1].full);
#ifdef PART_PROF
        n_log_last = n0 + n1;
#endif
        u32 nu = replay_units(n0, n1);
        split_post(JOB_MNT_REPLAY, n0 | n1 << 16, 0, nu);
        u32 w = SPLIT(0, 0, nu, replay_unit(u, n0, n1), );
        SPLIT_REST(w, nu, replay_unit(u, n0, n1));
        if (full) {                         /* a log was full: whole lists */
            volatile u8 *fb = IMG_LINE(0);
            for (int k = 0; k < 3; k++) {
                if (!(full & (1 << k)))
                    continue;
                for (u32 e = off[k][0]; e < off[k][NFP]; e++) {
                    u32 v = ent[e];
                    fb[ENT_DI(v)] = (u8)ENT_VAL(v);
                }
            }
        }
        wl[0].n = 0;                        /* (the slave clears its own at */
        wl[0].full = 0;                     /* the next gen) */
        gen++;
    }
    if (fpos >= FWIN_SLIDE) {               /* the font window back to 0 */
        u8 *d = fwin;
        for (u32 k = 0; k < FONT_N; k++)
            d[k] = d[fpos + k];
        for (u32 k = FONT_N; k < sizeof fwin; k++)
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
    /* FRT counts (1.39 us, 12000 = 1 VBlank): W the flip wait, R the last
     * frame's changes into this buffer, S the steps (scr), X the worst S;
     * C entries both changed the last frame; T, K the master's half
     * of the last scr with the wait for the slave */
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
    q = text_str(q, " M"); q = text_udec(q, t_mark, 5);
    text_draw(4, 2 + 2 * TEXT_CH, buf);
    /* V the slave's last job (its half of the last scr), P the master's
     * own half of it, Z the first word the slave took (of NW = 230); the
     * overlay font has no Q / N */
    q = buf;
    q = text_str(q, "V"); q = text_udec(q, CUR(s_scr_v), 5);
    q = text_str(q, " P"); q = text_udec(q, t_own, 5);
    q = text_str(q, " Z"); q = text_udec(q, CUR(s_scr_z), 3);
    text_draw(4, 2 + 3 * TEXT_CH, buf);
    /* I the mixer interrupt's share of V (V - I is the slave's own work),
     * L entries the slave changed in it (K is the master's), A the last
     * mix of one buffer was replaced by F: buffers the mixer's interrupt
     * had to mix itself since the start (sh/mixer.c mixer_poll) */
    q = buf;
    q = text_str(q, "I"); q = text_udec(q, CUR(s_scr_i), 5);
    q = text_str(q, " L"); q = text_udec(q, *(volatile u32 *)CACHE_THROUGH(&s_chg), 5);
    q = text_str(q, " F"); q = text_udec(q, SHARED->s_mix_late, 5);
    text_draw(4, 2 + 4 * TEXT_CH, buf);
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
