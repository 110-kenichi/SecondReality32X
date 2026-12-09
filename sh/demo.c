/*
 * Master SH2 entry: the part runner (sh/demo.h), or the stage-1 measurement
 * screen when built with -DTESTPAT (sh/master.c test_main).
 *
 * Part order and start part: common/parts.h. A part that is not ported yet
 * ends the run: the last picture stays on screen and the music goes on.
 */
#include "hw.h"
#include "shared.h"
#include "video.h"
#include "frt.h"
#include "vbl.h"
#include "demo.h"
#include "parts.h"
#include "sound_ipc.h"
#include "text.h"
#include "job.h"

int test_main(void);

/* ---- the parts' overlays (sh/sh.ld) ----
 * A part's code, constants and initialized data run from SDRAM at
 * __ovl_code, its .bss at __ovlb: copied / cleared when it starts
 * (2026-12-08: with all of them in SDRAM at once there was no room, and
 * the parts' frame code ran from ROM; ROM code is slow, sh/hw.h). */
extern u8 _ovl_code[], _ovlb[], _ovlb_end[], _ovl_rom[];   /* (C names: one _ less) */
#define OVL_SYM(g) extern u8 _load_start_ovl_##g[], _load_stop_ovl_##g[];
OVL_SYM(alku) OVL_SYM(beglogo) OVL_SYM(coman) OVL_SYM(cred) OVL_SYM(endlogo)
OVL_SYM(endscrl) OVL_SYM(glenz) OVL_SYM(jplogo) OVL_SYM(lens) OVL_SYM(minvball)
OVL_SYM(mntscrl) OVL_SYM(pam) OVL_SYM(panic) OVL_SYM(plz) OVL_SYM(rayscrl)
OVL_SYM(techno) OVL_SYM(tunneli) OVL_SYM(u2)
#define OVL(g) { _load_start_ovl_##g, _load_stop_ovl_##g }
static const struct { const u8 *s, *e; } ovl[PART_COUNT] = {
    [PART_ALKU] = OVL(alku),        [PART_U2A] = OVL(u2),
    [PART_PAM] = OVL(pam),          [PART_BEGLOGO] = OVL(beglogo),
    [PART_GLENZ] = OVL(glenz),      [PART_TUNNELI] = OVL(tunneli),
    [PART_TECHNO] = OVL(techno),    [PART_PANIC] = OVL(panic),
    [PART_MNTSCRL] = OVL(mntscrl),  [PART_LNSZOOM] = OVL(lens),
    [PART_PLZPART] = OVL(plz),      [PART_MINVBALL] = OVL(minvball),
    [PART_RAYSCRL] = OVL(rayscrl),  [PART_3DSINFLD] = OVL(coman),
    [PART_JPLOGO] = OVL(jplogo),    [PART_ENDLOGO] = OVL(endlogo),
    [PART_ENDSCRL] = OVL(endscrl),  [PART_U2E] = OVL(u2),
    [PART_CRED] = OVL(cred),
};

static void part_load(u32 part)
{
    /* the LMAs count from the start of ROM (sh/sh.ld __ovl_rom) */
    const u32 *s = (const u32 *)((u32)ovl[part].s + (u32)_ovl_rom);
    u32 n = (u32)(ovl[part].e - ovl[part].s) / 4;
    u32 *d = (u32 *)_ovl_code;
    for (u32 i = 0; i < n; i++)
        d[i] = s[i];
    u32 *b = (u32 *)_ovlb;
    n = (u32)(_ovlb_end - _ovlb) / 4;
    for (u32 i = 0; i < n; i++)
        b[i] = 0;
    cache_purge();                      /* (write-through: for safety) */
    job_post(JOB_PURGE, 0, 0);          /* the slave drops the old part's lines */
    job_wait();
}

static const part_def parts[PART_COUNT] = {
    [PART_ALKU]    = { "ALKU",    alku_init,    alku_frame },
    [PART_PAM]     = { "PAM",     pam_init,     pam_frame },
    [PART_LNSZOOM] = { "LNSZOOM", lens_init,    lens_frame },
    [PART_PLZPART] = { "PLZPART", plz_init,     plz_frame },
    [PART_3DSINFLD] = { "3DSINFLD", coman_init, coman_frame },
    [PART_JPLOGO]  = { "JPLOGO",  jplogo_init,  jplogo_frame },
    [PART_BEGLOGO] = { "BEGLOGO", beglogo_init, beglogo_frame },
    [PART_GLENZ]   = { "GLENZ",   glenz_init,   glenz_frame },
    [PART_TUNNELI]  = { "TUNNELI",  tunneli_init,  tunneli_frame },
    [PART_TECHNO]   = { "TECHNO",   techno_init,   techno_frame },
    [PART_PANIC]    = { "PANIC",    panic_init,    panic_frame },
    [PART_MNTSCRL]  = { "MNTSCRL",  mntscrl_init,  mntscrl_frame },
    [PART_MINVBALL] = { "MINVBALL", minvball_init, minvball_frame },
    [PART_RAYSCRL]  = { "RAYSCRL",  rayscrl_init,  rayscrl_frame },
    [PART_ENDLOGO] = { "ENDLOGO", endlogo_init, endlogo_frame },
    [PART_ENDSCRL] = { "ENDSCRL", endscrl_init, endscrl_frame },
    [PART_CRED]    = { "CRED",    cred_init,    cred_frame },
    [PART_U2A]     = { "U2A",     u2a_init,     u2a_frame },
    [PART_U2E]     = { "U2E",     u2e_init,     u2e_frame },
};
static const u8 run_order[] = PART_RUN_ORDER_INIT;

u8 demo_dac[768];
int demo_first;

const u8 *demo_data(u32 index, u32 *size)
{
    const u32 *dir = (const u32 *)(ROM_SH2_BASE + DATA_BASE);
    const u32 *e = (const u32 *)((const u8 *)&dir[2] + index * DIR_ENTRY_SIZE);
    if (dir[0] != DATA_MAGIC || index >= dir[1])
        return 0;
    if (size)
        *size = e[1];
    return (const u8 *)(ROM_SH2_BASE + e[0]);
}

u32 demo_mus_pos(void)
{
    return (SHARED->s_ord_row >> 8) & 0xFFFF;
}

int demo_mus_reached(u32 order, u32 row)
{
    return demo_mus_pos() >= (order << 8 | row);
}

/* DIS dis_musplus(): DIS/DISINT.ASM:242-282 muscode_6 (INDEMO), from
 * np_zplus and np_row (md/player.c; heard position, sh/mixer.c s_ord_row
 * = ord << 16 | row << 8 | zplus) */
int demo_musplus(void)
{
    u32 p = SHARED->s_ord_row;
    int bx = (p >> 8) & 0xFF, zplus = p & 0xFF, dx = -32;
    if (zplus == 0)
        return -32;                          /* je @@1a */
    if (zplus == 1 || (zplus != 2 && bx > 32)) {
        dx = bx - 64;                        /* @@1b */
        return dx < -32 ? -32 : dx;
    }
    dx = bx;                                 /* @@1e */
    return dx < 32 ? dx : -32;
}

/* DIS dis_sync(): DIS/DISINT.ASM:428-463 sync_10 (INDEMO): the part
 * number of the entry before the first one whose order:row is >= the
 * position. A threshold on the position, so "dis_sync() >= n" is already
 * "reached or passed" (AGENTS.md). Before the first entry (position 0)
 * the original reads the word before the table: 0 here. */
int demo_sync(void)
{
    static const u16 tab[][2] = {
        { 0x0000, 0 }, { 0x0200, 1 }, { 0x0300, 2 }, { 0x032f, 3 },
        { 0x042f, 4 }, { 0x052f, 5 }, { 0x062f, 6 }, { 0x072f, 7 },
        { 0x082f, 8 }, { 0x0900, 9 }, { 0x0d00, 10 }, { 0x3d00, 1 },
        { 0x3f00, 2 }, { 0x4100, 3 }, { 0x4200, 4 },
    };
    u32 dx = demo_mus_pos();
    for (u32 i = 0; i < sizeof tab / sizeof tab[0]; i++)
        if (dx <= tab[i][0])
            return i ? tab[i - 1][1] : 0;
    return tab[sizeof tab / sizeof tab[0] - 1][1];
}

/* "reached or passed" (AGENTS.md), as the A1200 port's dis_mus_reached:
 * once a value in (-32, lo] has been seen, any later value > lo counts,
 * also after the window; a value in (lo, 0) counts at once.
 * -32 does not arm: dis_musplus gives it before the music plays (zplus 0)
 * and everywhere outside the rows before a 0xFE, so it does not mean the
 * window is near (2026-12-08, ares: MINVBALL started alone at order 77
 * saw -32 before the music, then 0 at 77:00 after the 0xFE at 76, and
 * ended at its frame 40). The rows -31..lo before the window are at
 * least 10 (lo >= -21), too many to miss. */
int demo_musplus_reached(int *armed, int lo)
{
    int a = demo_musplus();
    if (a <= lo) {
        if (a > -32)
            *armed = 1;
        return 0;
    }
    if (a < 0)
        return 1;
    return *armed;
}

/* U2.ASM restartmus from the master: ask the 68000 (md/main.c) to start
 * module `song` (0 MUSIC0, 1 MUSIC1) at `order` (common/parts.h MUSREQ) */
void demo_music(u32 song, u32 order)
{
    static u32 seq;
    seq = seq % 15 + 1;                      /* 1..15 */
    MARS_COMM8 = MUSREQ(seq, song & 1, order & 0xFF);
}

void demo_draw_picture(const u8 *pixels)
{
    /* 32-bit reads from ROM, 32-bit writes to the frame buffer (AGENTS.md) */
    const u32 *src = (const u32 *)pixels;
    for (int y = 0; y < IMG_H; y++) {
        volatile u32 *d = (volatile u32 *)IMG_LINE(y);
        for (int i = 0; i < IMG_W / 4; i++)
            d[i] = *src++;
    }
}

void demo_dac_upload(void)
{
    static u16 pal[256];
    for (int i = 0; i < 256; i++) {
        const u8 *c = &demo_dac[i * 3];
        pal[i] = (u16)((c[0] >> 1) | (c[1] >> 1) << 5 | (c[2] >> 1) << 10);
    }
    video_set_palette(pal, 0, 256);
}

#ifdef SND_DIAG
void demo_snd_line(char *q)
{
    volatile shared_block *sh = SHARED;
#ifdef PWM_WATCH
    q = text_str(q, "L"); q = text_udec(q, sh->s_pw_l, 1);
    q = text_str(q, " W"); q = text_udec(q, sh->s_pw_w, 1);
    q = text_str(q, " T"); q = text_udec(q, sh->s_pw_tmin, 1);
    q = text_str(q, "-"); q = text_udec(q, sh->s_pw_tmax, 1);
    q = text_str(q, " D"); q = text_udec(q, sh->s_pw_dmin, 1);
    q = text_str(q, "-"); q = text_udec(q, sh->s_pw_dmax, 1);
    return;
#endif
    u32 p = sh->s_ev_pos;
    q = text_str(q, "G"); q = text_udec(q, sh->s_stale, 1);
    q = text_str(q, " E"); q = text_udec(q, sh->s_fifo_empty, 1);
    q = text_str(q, " F"); q = text_udec(q, sh->s_mix_late, 1);
    q = text_str(q, " U"); q = text_udec(q, sh->s_underruns, 1);
    q = text_str(q, " K"); q = text_udec(q, sh->s_full_restart, 1);
    q = text_str(q, " P"); q = text_udec(q, p >> 16, 1);
    q = text_str(q, "."); q = text_udec(q, (p >> 8) & 0xFF, 2);
}
#endif

int m_main(void)
{
#ifdef TESTPAT
    return test_main();
#else
    frt_init();
    video_init();
    MARS_INTMASK_LO = MARS_INT_V;   /* master VBlank interrupt (sh/vbl.h) */
    MARS_COMM8 = 0;                 /* no music request yet (parts.h MUSREQ) */

    u32 i = 0;                  /* START_PART's place in the run order */
    while (i < sizeof run_order && run_order[i] != START_PART)
        i++;
    for (; i < sizeof run_order; i++) {
        const part_def *p = &parts[run_order[i]];
        if (run_order[i] != START_PART) {       /* music between parts */
            if (run_order[i] == PART_GLENZ)
                demo_music(MUSIC_BEFORE_GLENZ);
            if (run_order[i] == PART_U2E)
                demo_music(MUSIC_BEFORE_U2E);
        }
        if (!p->init)                           /* not ported yet: stop here */
            break;
        demo_first = run_order[i] == START_PART;
        part_load(run_order[i]);
        p->init();
        u32 last = g_vbl.count, acc = 0;
        for (;;) {
            while (g_vbl.count == last) ;
            u32 now = g_vbl.count;
            /* 70 Hz frames: 70 / 60 per VBlank (7 / 6), remainder kept */
            acc += (now - last) * 7;
            last = now;
            u32 steps = acc / 6;
            acc -= steps * 6;
            if (p->frame(steps))
                break;
        }
        video_flip_settle();            /* the part's last swap done */
        /* the usual line tables for the next part, whatever this one
         * left (user instruction 2026-12-08: after PANIC, MNTSCRL drew
         * into rows PANIC's tables did not show) */
        video_std_lines_both();
    }
    for (;;) ;                      /* no more ported parts */
#endif
}
