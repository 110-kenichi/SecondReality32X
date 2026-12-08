/* the landscape column in "ideal" fixed point (int in the high word) from
 * block K0 on, against the exact x86 model, for every column of every step */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
typedef struct { int m, bxa, dxa; uint32_t inc; } blk;
static const blk B[] = {
#include "blocks.h"
};
static const short sin1024[1024] =
#include "sin1024.h"
;
static int16_t w1[32768], w2[32768];
static int16_t xs1, ys1;
static uint8_t outA[400], outB[400];
static int nA, nB;
static uint32_t sw(uint32_t v) { return v << 16 | v >> 16; }

/* exact, recording the written values bottom-up; at block K0 the state */
static uint32_t snapE, snapC; static int snapN;
static void exact(uint16_t si, uint16_t di, int K0, uint16_t *ssi, uint16_t *sdi)
{
    uint32_t eax = 0, ecx = 0xEC00FFFAu, t; unsigned cf;
    int16_t xs = xs1, ys = ys1;
#define AX ((uint16_t)eax)
#define SETAX(v) (eax = (eax & 0xFFFF0000u) | (uint16_t)(v))
    nA = 0;
    for (int k = 0; k < 128; k++) {
        if (k == K0) { snapE = eax; snapC = ecx; snapN = nA; *ssi = si; *sdi = di; }
        const blk *b = &B[k];
        if (k == 64) { xs *= 2; ys *= 2; }
        si += xs; di += ys;
        int16_t bx = (int16_t)(w1[si >> 1] + w2[di >> 1] + b->bxa);
        if ((int16_t)AX >= bx) goto seeko;
        {
            uint8_t dl = (uint8_t)((uint16_t)(bx + b->dxa) & 0xFF) >> 1;
            for (;;) {
                t = eax + b->inc; cf = t < eax; eax = t; SETAX(AX + cf);
                outA[nA++] = dl;
                if ((int16_t)AX >= bx) { cf = AX < (uint16_t)bx; goto seek1a; }
                t = eax + b->inc; cf = t < eax; eax = t; SETAX(AX + cf);
                outA[nA++] = dl;
                if ((int16_t)AX >= bx) goto seek2a;
                t = eax + b->inc; cf = t < eax; eax = t; SETAX(AX + cf);
                outA[nA++] = dl;
                t = ecx + 0x1E000000u; cf = t < ecx; ecx = t;
                ecx = (ecx & 0xFFFF0000u) | (uint16_t)(ecx + cf);
                if ((int16_t)AX >= bx) goto seeko;
            }
        seek2a:
            t = ecx + 0x0A000000u; cf = t < ecx; ecx = t;
        seek1a:
            {
                uint64_t s = (uint64_t)ecx + 0x0A000000u + cf;
                ecx = (uint32_t)s; cf = (unsigned)(s >> 32);
                ecx = (ecx & 0xFFFF0000u) | (uint16_t)(ecx + cf);
            }
        }
    seeko:
        t = eax + ecx; cf = t < eax; eax = t;
        if (b->m == 2) { uint64_t s = (uint64_t)eax + ecx + cf; eax = (uint32_t)s; cf = (unsigned)(s >> 32); }
        SETAX(AX + 0xFFFF + cf);
    }
}
/* fast from K0: V = int << 16 | frac (s32), K = seeko add */
static void fast(uint16_t si, uint16_t di, int K0)
{
    int16_t xs = xs1, ys = ys1;
    if (K0 > 64) { xs *= 2; ys *= 2; }
    memcpy(outB, outA, snapN); nB = snapN;
    uint32_t V = sw(snapE), C = sw(snapC);
    uint32_t K = K0 < 64 ? C - 65535u : 2 * C - 65534u;
    uint32_t CA = K0 < 64 ? 0x0A00 : 0x1400;
    for (int k = K0; k < 128; k++) {
        const blk *b = &B[k];
        if (k == 64) { xs *= 2; ys *= 2; K = 2 * K + 0x10000u; CA = 0x1400; }
        si += xs; di += ys;
        int32_t bx = w1[si >> 1] + w2[di >> 1] + b->bxa;
        if ((int32_t)V < (int32_t)((uint32_t)bx << 16)) {
            uint8_t dl = (uint8_t)((uint32_t)(bx + b->dxa) & 0xFF) >> 1;
            uint32_t X = sw(b->inc);
            do {
                V += X;
                outB[nB++] = dl;
                K += CA;
            } while ((int32_t)V < (int32_t)((uint32_t)bx << 16));
        }
        V += K;
    }
}
int main(int argc, char **argv)
{
    int K0 = argc > 1 ? atoi(argv[1]) : 1;
    FILE *f = fopen("W1DTA.BIN", "rb"); fread(w1, 2, 32768, f); fclose(f);
    f = fopen("W2DTA.BIN", "rb"); fread(w2, 2, 32768, f); fclose(f);
    int16_t rot = 0, rot2 = 0, xwav = 0, ywav = 0;
    long bad = 0, cols = 0, maxn = 0;
    for (int fr = 0; fr < 4444; fr++) {
        rot2 += 4; rot += sin1024[rot2 & 1023] / 15;
        int r = rot >> 3;
        int rsin = sin1024[r & 1023], rcos = sin1024[(r + 256) & 1023];
        int rsin2 = sin1024[(r + 177) & 1023], rcos2 = sin1024[(r + 177 + 256) & 1023];
        int16_t xw = xwav, yw = ywav;
        for (int a = 0; a < 160; a++) {
            int x = a - 80, y = 160;
            int16_t xa = (int16_t)(((long)x * rcos + (long)y * rsin) / 256L);
            int16_t ya = (int16_t)(((long)y * rcos2 - (long)x * rsin2) / 256L);
            xs1 = xa & ~1; ys1 = ya & ~1;
            uint16_t ssi, sdi;
            exact((uint16_t)(xw & ~1), (uint16_t)(yw & ~1), K0, &ssi, &sdi);
            fast(ssi, sdi, K0);
            cols++;
            if (nA > maxn) maxn = nA;
            if (nA != nB || memcmp(outA, outB, nA)) { if (bad < 5) printf("step %d col %d: n %d / %d\n", fr, a, nA, nB); bad++; }
            if (a == 80) { xwav += xa * 4; ywav += ya * 4; }
        }
    }
    printf("K0 %d: columns %ld, differing %ld, max rows %ld\n", K0, cols, bad, maxn);
    return 0;
}
