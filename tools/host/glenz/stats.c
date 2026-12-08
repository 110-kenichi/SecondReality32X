#include "orig.h"
int main(void)
{
    o_load(); o_bounce(); o_start();
    static u8 prev[65536];
    long maxch = 0; int maxf = 0;
    for (int f = 1; f <= 2300; f++) {
        memcpy(prev, o_vram, 64000);
        o_step(); o_render();
        long ch = 0; for (int i = 0; i < 64000; i++) ch += prev[i] != o_vram[i];
        if (ch > maxch) { maxch = ch; maxf = f; }
        if (f % 100 == 0) printf("f%d ch%ld ypos%d xs%d bs%d vis%d\n", f, ch, o_ypos, o_xscale, o_bscale, o_nvis);
    }
    printf("y1over %d slot32 %d maxvis %d maxev %d maxnl %d maxedges %d maxch %ld@%d\n",
        st_y1_over, st_slot32, st_maxvis, st_maxev, st_maxnl, st_maxedges, maxch, maxf);
}
