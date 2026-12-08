/* 3DSINFLD read-order cache model (SH7604: 4 KB, 4-way, 64 sets, 16 B lines, LRU).
 * layout: 0 interleaved w1/w2 (now), 1 separate w1 / w2 tables, 2 A: w1 table
 * + W2 from small tables S5 (1 KB), S6 (1 KB), T79 (256 B).
 * order: 0 column by column, 1 G columns stage by stage, 2 tiles G cols x K stages
 * The master's 100 columns (0..99) as one CPU; every frame cache reset. */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
static const short msin[] =
#include "sin1024.h"
;
#define SETS 64
static uint32_t tag[SETS][4]; static int age[SETS][4]; static int clk;
static long misses, reads, thr;
static void cache_reset(void) { memset(tag, 0xFF, sizeof tag); memset(age, 0, sizeof age); }
static void rd(uint32_t addr)
{
    reads++;
    uint32_t line = addr >> 4, set = line & (SETS - 1);
    clk++;
    for (int w = 0; w < 4; w++)
        if (tag[set][w] == line) { age[set][w] = clk; return; }
    misses++;
    int v = 0;
    for (int w = 1; w < 4; w++) if (age[set][w] < age[set][v]) v = w;
    tag[set][v] = line; age[set][v] = clk;
}
static int layout, nres;
static uint32_t S[160][128], D[160][128];
#define W1 0x06010000u
#define W2 0x06020800u
#define SM 0x06030000u
static void block(int a, int k)
{
    uint32_t s = S[a][k], d = D[a][k];
    if (layout == 0) { rd(W1 + s); rd(W1 + d); }
    else if (layout == 1) { rd(W1 + (s >> 1)); rd(W2 + (d >> 1)); }
    else if (layout == 3) { thr++; rd(W2 + (d >> 1)); }   /* w1 through, w2 cached */
    else {
        uint32_t i = d >> 1, k1 = (5 * i >> 5) & 1023, k2 = (i >> 4) & 1023;
        rd(W1 + (s >> 1));
        rd(SM + k1); rd(SM + 1024 + k2); rd(SM + 2048 + 100);
    }
    /* reserved lines: code + block constants (always hit, keep them hot) */
    for (int r = 0; r < nres; r++) rd(0x06000000u + r * 16);
}
int main(int argc, char **argv)
{
    layout = atoi(argv[1]);
    int order = atoi(argv[2]), G = argc > 3 ? atoi(argv[3]) : 1, K = argc > 4 ? atoi(argv[4]) : 127;
    nres = argc > 5 ? atoi(argv[5]) : 0;
    int16_t rot = 0, rot2 = 0, xwav = 0, ywav = 0;
    int16_t xsv[160], ysv[160];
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
        int16_t xa80 = xsv[80], ya80 = ysv[80];
        if (step % 30 == 0) {
            uint16_t xw = xwav, yw = ywav;
            for (int a = 0; a < 160; a++) {
                uint32_t s = (xw & ~1) + xsv[a], d = (yw & ~1) + 1 + ysv[a];
                int32_t xs = xsv[a], ys = ysv[a];
                for (int k = 1; k < 128; k++) {
                    if (k == 64) { xs *= 2; ys *= 2; }
                    s += xs; d += ys;
                    S[a][k] = (uint16_t)s; D[a][k] = (uint16_t)d;
                }
            }
            cache_reset();
            int n = 100;
            for (int a0 = 0; a0 < n; a0 += G)
                for (int k0 = 1; k0 < 128; k0 += K)
                    for (int k = k0; k < k0 + K && k < 128; k++)  /* order 1: K=1 */
                        for (int a = a0; a < a0 + G && a < n; a++)
                            if (order == 2) { /* tile: column-major inside */ }
                            else block(a, k);
            if (order == 2)
                for (int a0 = 0; a0 < n; a0 += G)
                    for (int k0 = 1; k0 < 128; k0 += K)
                        for (int a = a0; a < a0 + G && a < n; a++)
                            for (int k = k0; k < k0 + K && k < 128; k++)
                                block(a, k);
            frames++;
        }
        xwav += xa80 * 4; ywav += ya80 * 4;
    }
    long blocks = frames * 100L * 127, rr = reads - blocks * nres, mm = misses;
    printf("L%d O%d G%d K%d res%d: data reads/blk %.2f miss/blk %.3f thr/blk %.2f\n",
           layout, order, G, K, nres, (double)rr / blocks, (double)mm / blocks, (double)thr / blocks);
    return 0;
}
