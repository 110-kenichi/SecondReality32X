/* 3DSINFLD wave table reads: SH7604 cache model (4 KB, 4-way, 64 sets,
 * 16-byte lines, LRU) for orders of the reads. Per CPU: master columns
 * 0..99 (50 units from 0 up), slave 158,159,156,157.. down (30 units).
 * Motion as the part (rotation, xwav/ywav a step); a frame drawn every
 * DRAW steps. */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
static const short msin[] =
#include "sin1024.h"
;
#define SETS 64
static int ways = 4;
static uint32_t tag[SETS][4]; static int age[SETS][4]; static int clk;
static long misses, reads;
static void cache_reset(void) { memset(tag, 0xFF, sizeof tag); memset(age, 0, sizeof age); }
static void rd(uint32_t addr)
{
    reads++;
    uint32_t line = addr >> 4, set = line & (SETS - 1);
    clk++;
    for (int w = 0; w < ways; w++)
        if (tag[set][w] == line) { age[set][w] = clk; return; }
    misses++;
    int v = 0;
    for (int w = 1; w < ways; w++) if (age[set][w] < age[set][v]) v = w;
    tag[set][v] = line; age[set][v] = clk;
}
static int16_t xsv[160], ysv[160];
static uint16_t xw, yw;
/* positions of column a, block k (1..127) */
static void pos(int a, int k, uint32_t *ps, uint32_t *pd)
{
    uint32_t s = (xw & ~1) + xsv[a], d = (yw & ~1) + 1 + ysv[a];
    for (int j = 1; j <= k; j++) {
        int m = j >= 64 ? 2 : 1;
        s += xsv[a] * m; d += ysv[a] * m;
    }
    *ps = (uint16_t)s; *pd = (uint16_t)d;
}
static uint32_t S[160][128], D[160][128];
int main(int argc, char **argv)
{
    int order = atoi(argv[1]), G = argc > 2 ? atoi(argv[2]) : 2, DRAW = 3;
    if (argc > 3) ways = atoi(argv[3]);
    int16_t rot = 0, rot2 = 0, xwav = 0, ywav = 0;
    long frames = 0;
    for (int step = 0; step < 4444; step++) {
        rot2 += 4;
        rot += msin[rot2 & 1023] / 15;
        int r = rot >> 3;
        int rs = msin[r & 1023], rc = msin[(r + 256) & 1023];
        int rs2 = msin[(r + 177) & 1023], rc2 = msin[(r + 177 + 256) & 1023];
        for (int a = 0; a < 160; a++) {
            int x = a - 80, y = 160;
            xsv[a] = (int16_t)((x * rc + y * rs) / 256) & ~1;
            ysv[a] = (int16_t)((y * rc2 - x * rs2) / 256) & ~1;
        }
        int16_t xa80 = (int16_t)((160 * rs) / 256), ya80 = (int16_t)((160 * rc2) / 256);
        if (step % DRAW == 0 && step % 30 == 0) {
            xw = xwav; yw = ywav;
            for (int a = 0; a < 160; a++) {
                uint32_t s = (xw & ~1) + xsv[a], d = (yw & ~1) + 1 + ysv[a];
                int32_t xs = xsv[a], ys = ysv[a];
                for (int k = 1; k < 128; k++) {
                    if (k == 64) { xs *= 2; ys *= 2; }
                    s += xs; d += ys;
                    S[a][k] = (uint16_t)s; D[a][k] = (uint16_t)d;
                }
            }
            for (int cpu = 0; cpu < 2; cpu++) {
                cache_reset();
                int cols[100], n = 0;
                if (cpu == 0) for (int a = 0; a < 100; a++) cols[n++] = a;
                else for (int u = 79; u >= 50; u--) { cols[n++] = 2 * u; cols[n++] = 2 * u + 1; }
                if (order == 0) {               /* column by column */
                    for (int i = 0; i < n; i++)
                        for (int k = 1; k < 128; k++) { rd(S[cols[i]][k]); rd(D[cols[i]][k]); }
                } else {                        /* groups of G columns, block by block */
                    for (int i0 = 0; i0 < n; i0 += G)
                        for (int k = 1; k < 128; k++)
                            for (int i = i0; i < i0 + G && i < n; i++) { rd(S[cols[i]][k]); rd(D[cols[i]][k]); }
                }
            }
            frames++;
        }
        xwav += xa80 * 4; ywav += ya80 * 4;
    }
    printf("order %d G %d ways %d: frames %ld reads/frame %ld misses/frame %ld (%.3f)\n",
           order, G, ways, frames, reads / frames, misses / frames, (double)misses / reads);
    return 0;
}
