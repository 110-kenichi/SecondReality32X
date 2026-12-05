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
 * Speed and screen as MNTSCRL (sh/part_mntscrl.c, 2026-12-05; MNTSCRL
 * runs every frame on hardware with this, "スクロールはなめらか"): init()
 * turns WAT1..3 into SDRAM tables (part_work), one word per write: offset |
 * background << 16 | text step << 24; at most MAX_SCR scr calls a frame.
 * The three lists are disjoint and no offset appears twice (checked
 * 2026-12-05: 6176 + 6145 + 8537 = 20858 different offsets), so val[]
 * keeps, per entry, the value the original's page shows there. scr writes
 * only entries whose value changes and logs their numbers; after the flip
 * the other buffer gets the logged entries. If the log is full, the other
 * buffer gets every entry of the lists that frame used (slow, but the
 * same picture). fbuf moves by a pointer (fwin + fpos) instead of a copy.
 * Two SH2s as MNTSCRL (sh/split.h; 2026-12-05 user: "MNTSCRL はこれで完了。
 * 同じ仕組みを RAYSCRL に入れて"): each list is cut into chunks of CHUNK
 * entries (chf[] has the text offset at the start of each), and the
 * master takes chunks from the first up, the slave from the last down.
 * Each CPU writes its own log; the replay after the flip shares both logs
 * in pieces of 32 entries. Both purge their cache at the start of each
 * job, so val[] and the logs are read cached.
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
#define SKIP          0xFFFFu
#define CHUNK         128       /* entries a unit of the split */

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
static u32 *list[3], n_ent[3], n_ch[3];
static u16 *chf[3];             /* per chunk: text offset before it */
static u8 *val;                 /* per entry (all lists), see above */
typedef struct {
    u16 *log;                   /* entry numbers written this frame */
    u32 n, max;
    u8 full;                    /* bits: lists to copy whole (log full) */
} wlog_t;
static wlog_t wl[2];            /* [0] master, [1] slave */
static u32 gen;                 /* replays done (see rayscrl_slave) */
static u32 gen_seen;            /* the slave's: the gen its log is of */
#define CT(x) SPLIT_CT(x)
#ifdef PART_PROF
static u32 n_log_last;
static u16 t_scr, t_own, n_scr_chg;     /* the last scr: all, the master's
                                         * own chunks, its changes */
static u32 s_scr_v, s_scr_z, s_chg;     /* the slave's last scr: FRT counts,
                                         * first chunk it took, changes */
#endif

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

/* chunk c of list k (ROUTINES.ASM:202-230 putrouts1 for its entries):
 * text fnt (fbuf) */
static RAMCODE u16 *scr_chunk(u32 k, u32 c, const u8 *fnt, u16 *lg,
                              wlog_t *L, volatile u8 *fb)
{
    const u32 *e = list[k] + c * CHUNK, *end = list[k] + n_ent[k];
    if (end > e + CHUNK)
        end = e + CHUNK;
    u8 *vl = val + (u32)(e - list[0]);
    u16 *lend = L->log + L->max;
    const u8 *f = fnt + chf[k][c];
    for (; e < end; e++, vl++) {
        u32 v = *e;
        f += v >> 24;
        u8 c8 = *f;
        if (!c8)
            c8 = (u8)(v >> 16);             /* 0: the background */
        if (c8 != *vl) {
            u32 di = v & 0xFFFF;
            if (di == SKIP)                 /* only moves f (val[] stays) */
                continue;
            *vl = c8;
            fb[di] = c8;
            if (lg < lend)
                *lg++ = (u16)(vl - val);
            else
                L->full |= (u8)(1 << k);
        }
    }
    return lg;
}

/* the CPU's chunks of list k (sh/split.h); the master returns the first
 * chunk it did not take */
static RAMCODE u32 scr_half(int cpu, u32 tag, u32 k, const u8 *fnt)
{
    wlog_t *L = &wl[cpu];
    volatile u8 *fb = IMG_LINE(0);
    u16 *lg = L->log + L->n;
    u32 w = SPLIT(cpu, tag, n_ch[k], lg = scr_chunk(k, u, fnt, lg, L, fb),
                  L->n = (u32)(lg - L->log));
    L->n = (u32)(lg - L->log);
    return w;
}

static void scr(void)
{
#ifdef PART_PROF
    u16 ts = frt_read();
    u32 n0 = wl[0].n;
#endif
    u32 k = sss;
    split_post(JOB_RAY_SCR, k | (gen & 0xFFFF) << 16, fbuf, n_ch[k]);
    u32 w = scr_half(0, 0, k, fbuf);
#ifdef PART_PROF
    t_own = (u16)(frt_read() - ts);
#endif
    wlog_t *L = &wl[0];
    u16 *lg = L->log + L->n;
    SPLIT_REST(w, n_ch[k], lg = scr_chunk(k, u, fbuf, lg, L, IMG_LINE(0)));
    L->n = (u32)(lg - L->log);
#ifdef PART_PROF
    t_scr = (u16)(frt_read() - ts);
    n_scr_chg = (u16)(wl[0].n - n0);
#endif
}

/* after the flip: the other buffer gets the entries the last frame
 * changed (both logs); unit u: 32 entries of log 0 (u < U0), then log 1 */
static RAMCODE void replay_unit(u32 u, u32 n0, u32 n1)
{
    volatile u8 *fb = IMG_LINE(0);
    const u32 *all = list[0];
    u32 U0 = (n0 + 31) / 32, i, e;
    const u16 *l;
    if (u < U0) {
        l = wl[0].log; i = u * 32; e = n0;
    } else {
        l = wl[1].log; i = (u - U0) * 32; e = n1;
    }
    u32 i1 = i + 32 < e ? i + 32 : e;
    for (; i < i1; i++) {
        u32 x = l[i];
        fb[all[x] & 0xFFFF] = val[x];
    }
}

static u32 replay_units(u32 n0, u32 n1)
{
    return (n0 + 31) / 32 + (n1 + 31) / 32;
}

/* jobs for the slave (sh/slave.c), seq = the job's number. SCR: a = list
 * | gen << 16, b = fbuf; REPLAY: a = n0 | n1 << 16 (the logs). gen counts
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
        u32 n0 = a & 0xFFFF, n1 = a >> 16;
        SPLIT(1, tag, replay_units(n0, n1), replay_unit(u, n0, n1), );
    }
}

/* :183-185 */
static void move_text(void)
{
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
    u32 *w = part_work;
    for (int k = 0; k < 3; k++) {
        list[k] = w;
        w = make_list((const u16 *)demo_data(DATA_WAT1 + k, 0), w);
        n_ent[k] = (u32)(w - list[k]);
    }
    u32 n = (u32)(w - part_work);           /* entries of all lists */
    u16 *cw = (u16 *)w;                     /* chunk starts */
    for (int k = 0; k < 3; k++) {
        n_ch[k] = (n_ent[k] + CHUNK - 1) / CHUNK;
        chf[k] = cw;
        u32 f = 0;
        for (u32 i = 0; i < n_ent[k]; i++) {
            if (i % CHUNK == 0)
                *cw++ = (u16)f;
            f += list[k][i] >> 24;
        }
    }
    val = (u8 *)cw;
    u32 lo = ((u32)(val + n - (u8 *)part_work) + 3) & ~3u;
    u16 *lg = (u16 *)((u8 *)part_work + lo);
    u8 *wend = (u8 *)part_work + PART_WORK_BYTES;
    if ((u8 *)lg + 2048 > wend)             /* too small: stop */
        for (;;) video_set_border(255);
    u32 lmax = (u32)(wend - (u8 *)lg) / 4;  /* entries per CPU log */
    for (int c = 0; c < 2; c++) {
        wl[c].log = lg + c * lmax;
        wl[c].max = lmax;
        wl[c].n = 0;
        wl[c].full = 0;
    }
    gen = 0;
    gen_seen = 0;                           /* (before JOB_PURGE) */
    for (u32 i = 0; i < n; i++) {           /* both buffers: the background */
        u32 di = part_work[i] & 0xFFFF;
        val[i] = di == SKIP ? 0 : bg[di];
    }
    fpos = 0;
    for (u32 i = 0; i < sizeof fwin; i++)
        fwin[i] = 0;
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
         * the last frame changed; after this it equals val[] */
        u32 n0 = wl[0].n, n1 = CT(wl[1].n);
        u8 full = wl[0].full | *(volatile u8 *)CACHE_THROUGH(&wl[1].full);
#ifdef PART_PROF
        n_log_last = n0 + n1;
#endif
        u32 nu = replay_units(n0, n1);
        split_post(JOB_RAY_REPLAY, n0 | n1 << 16, 0, nu);
        u32 w = SPLIT(0, 0, nu, replay_unit(u, n0, n1), );
        SPLIT_REST(w, nu, replay_unit(u, n0, n1));
        volatile u8 *fb = IMG_LINE(0);
        const u32 *all = list[0];
        for (int k = 0; k < 3; k++) {       /* a log was full: whole lists */
            if (!(full & (1 << k)))
                continue;
            const u32 *e = list[k];
            const u8 *vl = val + (u32)(e - all);
            for (u32 i = 0; i < n_ent[k]; i++) {
                u32 di = e[i] & 0xFFFF;
                if (di != SKIP)
                    fb[di] = vl[i];
            }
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
    text_draw(4, 2 + 2 * TEXT_CH, buf);
    /* the last scr: T all, P the master's own chunks, V the slave's */
    q = buf;
    q = text_str(q, "T"); q = text_udec(q, t_scr, 5);
    q = text_str(q, " P"); q = text_udec(q, t_own, 5);
    q = text_str(q, " V"); q = text_udec(q, CT(s_scr_v), 5);
    text_draw(4, 2 + 3 * TEXT_CH, buf);
    /* K, L changes of the master / the slave in it, Z the first chunk the
     * slave took (all = n_ch), F buffers the mixer's interrupt had to mix */
    q = buf;
    q = text_str(q, "K"); q = text_udec(q, n_scr_chg, 4);
    q = text_str(q, " L"); q = text_udec(q, CT(s_chg), 4);
    q = text_str(q, " Z"); q = text_udec(q, CT(s_scr_z), 2);
    q = text_str(q, " F"); q = text_udec(q, SHARED->s_mix_late, 3);
    text_draw(4, 2 + 4 * TEXT_CH, buf);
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
