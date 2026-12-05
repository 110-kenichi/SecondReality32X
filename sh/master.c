/*
 * Master SH2, stage 1: frame buffer set-up, split control, measurement screen.
 *
 * Per frame:
 *   1. read pad 1 (COMM8, written by the 68000), update the split parameters
 *   2. publish the parameters, then the frame number (shared.h)
 *   3. render the master's lines and time them with the FRT
 *   4. wait for the slave's frame number, take its time
 *   5. draw the measurement text, request the buffer swap, wait for VBlank
 *
 * Pad: A = band / interleave, Up/Down = band line or master lines per period,
 *      Left/Right = slave lines per period (band: band line by 1),
 *      B = load passes 1..8, C = load profile, START = line write kind
 *      (K0 pattern, K1 fill 32-bit, K2 fill 32-bit x8 unrolled, K3 fill 8-bit,
 *      K4 fill 16-bit, K5-K9 whole screen by the master alone, K10-K12 line
 *      built per pixel; testpat.h).
 */
#include "hw.h"
#include "shared.h"
#include "video.h"
#include "frt.h"
#include "testpat.h"
#include "text.h"
#include "vbl.h"

shared_block g_shared __attribute__((aligned(16)));
volatile vbl_state g_vbl;

/* Start-up split. Design doc (2026-12-04): polygon parts split by alternate
 * lines; band split starts at 100/100. Override with make DEFS=... */
#ifndef DEF_MODE
#define DEF_MODE SPLIT_INTERLEAVE
#endif
#ifndef DEF_BAND
#define DEF_BAND 100
#endif
#ifndef DEF_IL_M
#define DEF_IL_M 1
#endif
#ifndef DEF_IL_S
#define DEF_IL_S 1
#endif
#ifndef DEF_WORK
#define DEF_WORK 1
#endif
#ifndef DEF_PROFILE
#define DEF_PROFILE 0
#endif
#ifndef DEF_KIND
#define DEF_KIND TP_PATTERN
#endif

#define IL_MAX   32
#define WORK_MAX 8

/* Test colours only (not from the original). */
static void make_palette(void)
{
    static u16 pal[80];
    pal[0] = COLOR(0, 0, 0);
    pal[PAL_TEXT_FG] = COLOR(31, 31, 31);
    pal[PAL_TEXT_BG] = COLOR(2, 2, 2);
    for (int i = 3; i < 16; i++)
        pal[i] = 0;
    for (int i = 0; i < 32; i++) {
        pal[PAL_MASTER + i] = COLOR(8 + i * 23 / 31, i * 10 / 31, 0);
        pal[PAL_SLAVE + i]  = COLOR(0, i * 14 / 31, 8 + i * 23 / 31);
    }
    video_set_palette(pal, 0, 80);
}

static void handle_input(split_params *p, u16 press)
{
    if (press & PAD_A)
        p->mode = p->mode == SPLIT_BAND ? SPLIT_INTERLEAVE : SPLIT_BAND;
    if (p->mode == SPLIT_BAND) {
        int b = (int)p->band;
        if (press & PAD_UP)    b -= 4;
        if (press & PAD_DOWN)  b += 4;
        if (press & PAD_LEFT)  b -= 1;
        if (press & PAD_RIGHT) b += 1;
        if (b < 0) b = 0;
        if (b > IMG_H) b = IMG_H;
        p->band = (u32)b;
    } else {
        if ((press & PAD_UP) && p->il_m < IL_MAX)   p->il_m++;
        if ((press & PAD_DOWN) && p->il_m > 1)      p->il_m--;
        if ((press & PAD_RIGHT) && p->il_s < IL_MAX) p->il_s++;
        if ((press & PAD_LEFT) && p->il_s > 1)      p->il_s--;
    }
    if (press & PAD_B)
        p->work = p->work >= WORK_MAX ? 1 : p->work + 1;
    if (press & PAD_C)
        p->profile = (p->profile + 1) % 3;
    if (press & PAD_START)
        p->kind = (p->kind + 1) % TP_KINDS;
}

static void publish(volatile shared_block *sh, const split_params *p, u32 frame)
{
    sh->p.mode = p->mode;
    sh->p.band = p->band;
    sh->p.il_m = p->il_m;
    sh->p.il_s = p->il_s;
    sh->p.work = p->work;
    sh->p.profile = p->profile;
    sh->p.phase = p->phase;
    sh->p.kind = p->kind;
    sh->m_frame = frame;          /* last: the slave starts on this */
}

/* Text at 2x size (12x18 cells), three lines:
 *   I 1:1 W1 P0 K0 V1        split, load passes, load profile, write kind,
 *                            VBlanks/frame
 *   M 009463 S 009470 F 011998   FRT ticks: master render, slave render,
 *                                one VBlank period
 *   M 079% S 079% TICK 1.39US    render time / VBlank period
 *   MIX 001234 010% MAX 001300   slave PWM mix of one buffer (368 samples =
 *                                1 frame): last, / VBlank period, largest
 *   O 00 R 00 Z 00 U 0           music as heard: order, row, Z info,
 *                                tick records the mixer was missing
 */
static void draw_stats(const split_params *p, u32 m_ticks, u32 s_ticks,
                       u32 vbl_ticks, u32 vbls)
{
    char buf[48], *q;

    q = buf;
    if (p->mode == SPLIT_BAND) {
        q = text_str(q, "B ");
        q = text_udec(q, p->band, 3);
    } else {
        q = text_str(q, "I ");
        q = text_udec(q, p->il_m, 0);
        q = text_str(q, ":");
        q = text_udec(q, p->il_s, 0);
    }
    q = text_str(q, " W");
    q = text_udec(q, p->work, 0);
    q = text_str(q, " P");
    q = text_udec(q, p->profile, 0);
    q = text_str(q, " K");
    q = text_udec(q, p->kind, 0);
    q = text_str(q, " V");
    q = text_udec(q, vbls, 0);
    if (!video_is_ntsc())
        q = text_str(q, " PAL!");
    text_draw(4, 2, buf);

    q = text_str(buf, "M ");
    q = text_udec(q, m_ticks, 6);
    q = text_str(q, " S ");
    q = text_udec(q, s_ticks, 6);
    q = text_str(q, " F ");
    q = text_udec(q, vbl_ticks, 6);
    text_draw(4, 2 + TEXT_CH, buf);

    if (vbl_ticks) {
        q = text_str(buf, "M ");
        q = text_udec(q, m_ticks * 100 / vbl_ticks, 3);
        q = text_str(q, "% S ");
        q = text_udec(q, s_ticks * 100 / vbl_ticks, 3);
        q = text_str(q, "% TICK 1.39US");
        text_draw(4, 2 + 2 * TEXT_CH, buf);
    }

    volatile shared_block *sh = SHARED;
    u32 mix = sh->s_mix_ticks;
    q = text_str(buf, "MIX ");
    q = text_udec(q, mix, 6);
    q = text_str(q, " ");
    q = text_udec(q, vbl_ticks ? mix * 100 / vbl_ticks : 0, 3);
    q = text_str(q, "% MAX ");
    q = text_udec(q, sh->s_mix_max, 6);
    text_draw(4, 2 + 3 * TEXT_CH, buf);

    u32 pos = sh->s_ord_row;
    q = text_str(buf, "O ");
    q = text_udec(q, pos >> 16, 2);
    q = text_str(q, " R ");
    q = text_udec(q, (pos >> 8) & 0xFF, 2);
    q = text_str(q, " Z ");
    q = text_udec(q, sh->s_zinfo >> 8, 2);
    q = text_str(q, " U ");
    q = text_udec(q, sh->s_underruns, 0);
    text_draw(4, 2 + 4 * TEXT_CH, buf);

    /* the buffer that set MAX: its number, the music position mixed in it,
     * CMD packets taken during its mix, voices mixed */
    q = text_str(buf, "B ");
    q = text_udec(q, sh->s_max_buffer, 5);
    q = text_str(q, " O ");
    q = text_udec(q, sh->s_max_pos >> 16, 2);
    q = text_str(q, " R ");
    q = text_udec(q, (sh->s_max_pos >> 8) & 0xFF, 2);
    q = text_str(q, " C ");
    q = text_udec(q, sh->s_max_cmds, 0);
    q = text_str(q, " V ");
    q = text_udec(q, sh->s_max_voices, 0);
    text_draw(4, 2 + 5 * TEXT_CH, buf);

    /* ROM read cost of one buffer at steps 1, 2, 4, 10 (sh/mixer.c rom_bench):
     * C cached, T cache-through; X = step from which the mixer reads through
     * (0 = never) */
    q = text_str(buf, "C");
    for (u32 i = 0; i < BENCH_STEPS; i++) {
        q = text_str(q, " ");
        q = text_udec(q, sh->s_bench_cached[i], 4);
    }
    text_draw(4, 2 + 7 * TEXT_CH, buf);
    q = text_str(buf, "T");
    for (u32 i = 0; i < BENCH_STEPS; i++) {
        q = text_str(q, " ");
        q = text_udec(q, sh->s_bench_through[i], 4);
    }
    q = text_str(q, " X");                  /* bytes per sample, 1 decimal */
    if (sh->s_ct_step == ~0u) {
        q = text_str(q, "0");
    } else {
        q = text_udec(q, sh->s_ct_step >> 16, 0);
        q = text_str(q, ".");
        q = text_udec(q, ((sh->s_ct_step & 0xFFFF) * 10) >> 16, 0);
    }
    text_draw(4, 2 + 8 * TEXT_CH, buf);

    if (p->kind == TP_DMACOPY || p->kind == TP_DMAFILL) {
        u32 wd, wb;
        testpat_dma_work(&wd, &wb);
        q = text_str(buf, "W ");            /* CPU loop with the DMA running */
        q = text_udec(q, wd, 6);
        q = text_str(q, " B ");             /* the same loop alone */
        q = text_udec(q, wb, 6);
        text_draw(4, 2 + 6 * TEXT_CH, buf);
    }
}

int test_main(void)
{
    volatile shared_block *sh = SHARED;
    split_params p = { DEF_MODE, DEF_BAND, DEF_IL_M, DEF_IL_S, DEF_WORK, DEF_PROFILE, 0, DEF_KIND };
    u32 frame = 0, m_ticks = 0, s_ticks = 0, vbl_ticks = 0, vbls = 0;
    u16 prev_pad = 0;

    frt_init();
    video_init();
    make_palette();

    MARS_INTMASK_LO = MARS_INT_V;   /* master VBlank interrupt (sh/vbl.h) */

    u16 t_flip = frt_read();
    u32 c_flip = g_vbl.count;

    for (;;) {
        u16 pad = MARS_COMM8 & 0x00FF;
        handle_input(&p, (u16)(pad & ~prev_pad));
        prev_pad = pad;
        p.phase++;

        publish(sh, &p, ++frame);

        m_ticks = testpat_render(CPU_MASTER, &p);   /* render only */

        while (sh->s_frame != frame) ;
        s_ticks = sh->s_ticks;

        draw_stats(&p, m_ticks, s_ticks, vbl_ticks, vbls);

        video_flip_request();
        video_flip_wait();

        /* VBlanks per frame. The swap and the VBlank interrupt happen at the
         * same moment, so the interrupt count read here may or may not include
         * this VBlank yet (+-1). Up to 4 VBlanks the 16-bit FRT time between
         * swaps (no wrap below 91 ms = 7.6 VBlanks) divided by the measured
         * VBlank period is used instead, rounded; slower frames use the count. */
        u16 now = frt_read();
        u32 c = g_vbl.count;
        u32 dt = (u16)(now - t_flip);
        vbl_ticks = g_vbl.period;
        if (c - c_flip <= 4 && vbl_ticks)
            vbls = (dt + vbl_ticks / 2) / vbl_ticks;
        else
            vbls = c - c_flip;
        t_flip = now;
        c_flip = c;
    }
    return 0;
}
