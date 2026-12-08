/* host model of COMAN (3DSINFLD): MAIN.C doit + THELOOP.INC with x86 flags */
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
static uint8_t vbuf[65536];
static uint8_t written[65536];          /* this step */
static long st_cf1, st_seek1a, st_minrow = 999, st_steps, st_writes;
static int16_t xs1, ys1, xs2, ys2;
static int cpp_mode;                    /* 1: C++'s cf=0 at seek1a */

static void theloop(uint16_t si, uint16_t di, uint16_t bp)
{
    uint32_t eax = 0, ecx = 0xEC00FFFAu, t;
    unsigned cf;
#define AX ((uint16_t)eax)
#define SETAX(v) (eax = (eax & 0xFFFF0000u) | (uint16_t)(v))
    for (int k = 0; k < 128; k++) {
        const blk *b = &B[k];
        st_steps++;
        si += b->m == 1 ? xs1 : xs2;
        di += b->m == 1 ? ys1 : ys2;
        int16_t bx = (int16_t)(w1[si >> 1] + w2[di >> 1] + b->bxa);
        if ((int16_t)AX >= bx)
            goto seeko;
        {
            uint8_t dl = (uint8_t)((uint16_t)(bx + b->dxa) & 0xFF) >> 1;
            for (;;) {
                t = eax + b->inc; cf = t < eax; eax = t; SETAX(AX + cf);
                vbuf[bp] = dl; written[bp] = 1; st_writes++;
                if (bp / 160 < st_minrow) st_minrow = bp / 160;
                if ((int16_t)AX >= bx) { cf = AX < (uint16_t)bx; goto seek1a; }
                t = eax + b->inc; cf = t < eax; eax = t; SETAX(AX + cf);
                vbuf[(uint16_t)(bp - 160)] = dl; written[(uint16_t)(bp - 160)] = 1; st_writes++;
                if ((int16_t)AX >= bx) goto seek2a;
                t = eax + b->inc; cf = t < eax; eax = t; SETAX(AX + cf);
                vbuf[(uint16_t)(bp - 320)] = dl; written[(uint16_t)(bp - 320)] = 1; st_writes++;
                if ((bp - 320) / 160 < st_minrow) st_minrow = (bp - 320) / 160;
                t = ecx + 0x1E000000u; cf = t < ecx; ecx = t;
                ecx = (ecx & 0xFFFF0000u) | (uint16_t)(ecx + cf);
                bp -= 480;
                if ((int16_t)AX >= bx) goto seeko;
            }
        seek2a:
            bp -= 160;
            t = ecx + 0x0A000000u; cf = t < ecx; ecx = t;
            goto seek1a_cf;
        seek1a:
            st_seek1a++;
            if (cf) st_cf1++;
            if (cpp_mode) cf = 0;
        seek1a_cf:
            {
                uint64_t s = (uint64_t)ecx + 0x0A000000u + cf;
                ecx = (uint32_t)s; cf = (unsigned)(s >> 32);
                ecx = (ecx & 0xFFFF0000u) | (uint16_t)(ecx + cf);
                bp -= 160;
            }
        }
    seeko:
        t = eax + ecx; cf = t < eax; eax = t;
        if (b->m == 2) {
            uint64_t s = (uint64_t)eax + ecx + cf;
            eax = (uint32_t)s; cf = (unsigned)(s >> 32);
        }
        SETAX(AX + 0xFFFF + cf);
    }
}

/* the step's screen (page content as docopy leaves it; rows above the
 * clear band black) */
static uint8_t scr[200][320];
int main(int argc, char **argv)
{
    FILE *f = fopen("W1DTA.BIN", "rb"); fread(w1, 2, 32768, f); fclose(f);
    f = fopen("W2DTA.BIN", "rb"); fread(w2, 2, 32768, f); fclose(f);
    cpp_mode = argc > 1 && !strcmp(argv[1], "cpp");
    const char *out = argc > 2 ? argv[2] : NULL;
    FILE *fo = out ? fopen(out, "wb") : NULL;
    int startrise = 160, frame = 0;
    int16_t rot = 0, rot2 = 0, xwav = 0, ywav = 0;
    long stale_vis = 0, top_written_lt68 = 0, maxsteps = 0, maxwrites = 0;
    int nframes = argc > 3 ? atoi(argv[3]) : 2600;
    for (int fr = 0; fr < nframes; fr++) {
        /* frepeat = 1; musplus not modelled (the start rise only) */
        if (frame < 400 && startrise > 0) startrise--;
        rot2 += 4;
        rot += sin1024[rot2 & 1023] / 15;
        int r = rot >> 3;
        int rsin = sin1024[r & 1023], rcos = sin1024[(r + 256) & 1023];
        int rsin2 = sin1024[(r + 177) & 1023], rcos2 = sin1024[(r + 177 + 256) & 1023];
        int16_t xw = xwav, yw = ywav;
        memset(written, 0, sizeof written);
        long s0 = st_steps, w0 = st_writes;
        for (int a = 0; a < 160; a++) {
            int x = a - 80, y = 160;
            int16_t xa = (int16_t)(((long)x * rcos + (long)y * rsin) / 256L);
            int16_t ya = (int16_t)(((long)y * rcos2 - (long)x * rsin2) / 256L);
            int b = (a & 1) * 80 + (a >> 1) + 199 * 160;
            xs1 = xa & ~1; ys1 = ya & ~1; xs2 = xs1 * 2; ys2 = ys1 * 2;
            theloop((uint16_t)(xw & ~1), (uint16_t)(yw & ~1), (uint16_t)b);
            if (a == 80) { xwav += xa * 4; ywav += ya * 4; }
        }
        if (st_steps - s0 > maxsteps) maxsteps = st_steps - s0;
        if (st_writes - w0 > maxwrites) maxwrites = st_writes - w0;
        frame++;
        /* docopy */
        memset(scr, 0, sizeof scr);
        for (int yy = 70 + startrise; yy < 200; yy++) {
            int vr = 60 + yy - 70 - startrise;
            for (int a = 0; a < 160; a++) {
                int o = vr * 160 + (a & 1) * 80 + (a >> 1);
                scr[yy][2 * a] = scr[yy][2 * a + 1] = vbuf[o];
                if (!written[o]) {
                    if (vr >= 68 && vr < 98) ; /* cleared last step */
                    else if (vbuf[o]) stale_vis++;
                }
            }
        }
        for (int o = 60 * 160; o < 68 * 160; o++)
            if (written[o]) top_written_lt68++;
        memset(vbuf + 68 * 160, 0, 30 * 160);
        if (fo) fwrite(scr, 1, sizeof scr, fo);
    }
    printf("frames %d: seek1a %ld cf1 %ld minrow %ld; stale visible px %ld; writes in rows 60..67 %ld; max steps %ld writes %ld; avg writes %ld\n",
           nframes, st_seek1a, st_cf1, st_minrow, stale_vis, top_written_lt68, maxsteps, maxwrites, st_writes / nframes);
    if (fo) fclose(fo);
    return 0;
}
