#include "testpat.h"
#include "video.h"
#include "frt.h"

int line_owner(const split_params *p, int y)
{
    if (p->mode == SPLIT_BAND)
        return y < (int)p->band ? CPU_MASTER : CPU_SLAVE;
    u32 period = p->il_m + p->il_s;
    return ((u32)y % period) < p->il_m ? CPU_MASTER : CPU_SLAVE;
}

static int line_weight(u32 profile, int y)
{
    if (profile == 1)
        return y >= IMG_H / 2 ? 4 : 1;
    if (profile == 2)
        return y < IMG_H / 2 ? 4 : 1;
    return 1;
}

u32 testpat_render(int cpu, const split_params *p)
{
    u32 base = cpu == CPU_MASTER ? PAL_MASTER : PAL_SLAVE;
    u32 total = 0;
    u16 prev = frt_read();
    for (int y = 0; y < IMG_H; y++) {
        if (line_owner(p, y) != cpu)
            continue;
        volatile u32 *d = (volatile u32 *)IMG_LINE(y);
        int passes = (int)p->work * line_weight(p->profile, y);
        for (int k = 0; k < passes; k++) {
            /* diagonal stripes, 32 colours per CPU */
            u32 v = (u32)y + p->phase + (u32)k;
            for (int x = 0; x < IMG_W; x += 4) {
                u32 c0 = base + ((x + v) & 31);
                u32 c1 = base + ((x + 1 + v) & 31);
                u32 c2 = base + ((x + 2 + v) & 31);
                u32 c3 = base + ((x + 3 + v) & 31);
                d[x >> 2] = (c0 << 24) | (c1 << 16) | (c2 << 8) | c3;
            }
        }
        u16 now = frt_read();
        total += (u16)(now - prev);
        prev = now;
    }
    u16 now = frt_read();
    return total + (u16)(now - prev);
}
