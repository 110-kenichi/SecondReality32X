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

int test_main(void);

static const part_def parts[PART_COUNT] = {
    [PART_BEGLOGO] = { "BEGLOGO", beglogo_init, beglogo_frame },
};

u8 demo_dac[768];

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

void demo_dac_upload(void)
{
    static u16 pal[256];
    for (int i = 0; i < 256; i++) {
        const u8 *c = &demo_dac[i * 3];
        pal[i] = (u16)((c[0] >> 1) | (c[1] >> 1) << 5 | (c[2] >> 1) << 10);
    }
    video_set_palette(pal, 0, 256);
}

int m_main(void)
{
#ifdef TESTPAT
    return test_main();
#else
    frt_init();
    video_init();
    MARS_INTMASK_LO = MARS_INT_V;   /* master VBlank interrupt (sh/vbl.h) */

    for (u32 n = START_PART; n < PART_COUNT && parts[n].init; n++) {
        const part_def *p = &parts[n];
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
    }
    for (;;) ;                      /* no more ported parts */
#endif
}
