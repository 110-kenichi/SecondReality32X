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
 *      B = load passes 1..8, C = load profile, START = text on/off.
 */
#include "hw.h"
#include "shared.h"
#include "video.h"
#include "frt.h"
#include "testpat.h"
#include "text.h"

shared_block g_shared __attribute__((aligned(16)));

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

static void handle_input(split_params *p, u16 press, int *stats)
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
        *stats = !*stats;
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
    sh->m_frame = frame;          /* last: the slave starts on this */
}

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
    q = text_str(q, " V");
    q = text_udec(q, vbls, 0);
    if (!video_is_ntsc())
        q = text_str(q, " PAL!");
    text_draw(1, 1, buf);

    /* FRT ticks: master render, slave render, one VBlank period */
    q = text_str(buf, "M ");
    q = text_udec(q, m_ticks, 5);
    q = text_str(q, " S ");
    q = text_udec(q, s_ticks, 5);
    q = text_str(q, " F ");
    q = text_udec(q, vbl_ticks, 5);
    text_draw(1, 10, buf);

    /* render time as % of one VBlank period */
    if (vbl_ticks) {
        q = text_str(buf, "M ");
        q = text_udec(q, m_ticks * 100 / vbl_ticks, 3);
        q = text_str(q, "% S ");
        q = text_udec(q, s_ticks * 100 / vbl_ticks, 3);
        q = text_str(q, "%");
        text_draw(1, 19, buf);
    }
}

int m_main(void)
{
    volatile shared_block *sh = SHARED;
    split_params p = { DEF_MODE, DEF_BAND, DEF_IL_M, DEF_IL_S, DEF_WORK, DEF_PROFILE, 0 };
    u32 frame = 0, m_ticks = 0, s_ticks = 0, vbl_ticks = 0, vbls = 0;
    u16 prev_pad = 0;
    int stats = 1;

    frt_init();
    video_init();
    make_palette();

    u16 t_flip = frt_read();
    u32 vbl_prev = MARS_COMM12;

    for (;;) {
        u16 pad = MARS_COMM8 & 0x00FF;
        handle_input(&p, (u16)(pad & ~prev_pad), &stats);
        prev_pad = pad;
        p.phase++;

        publish(sh, &p, ++frame);

        u16 t0 = frt_read();
        testpat_render(CPU_MASTER, &p);
        m_ticks = (u16)(frt_read() - t0);

        while (sh->s_frame != frame) ;
        s_ticks = sh->s_ticks;

        if (stats)
            draw_stats(&p, m_ticks, s_ticks, vbl_ticks, vbls);

        video_flip_request();
        video_flip_wait();

        /* frame length: FRT ticks between swaps, divided by the 68000's
         * VBlank count over the same time = ticks per VBlank */
        u16 now = frt_read();
        u32 v = MARS_COMM12;
        u32 dt = (u16)(now - t_flip);
        vbls = v - vbl_prev;
        vbl_ticks = vbls ? dt / vbls : 0;
        t_flip = now;
        vbl_prev = v;
    }
    return 0;
}
