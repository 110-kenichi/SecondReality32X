/* Host check of sh/part_jplogo.c against a model of the original JP.C
 * (main + doit) on the 200 filtered rows: every frame the part shows
 * (through its line table) against the model's lines 2 oy. The zoom
 * routines' pixel tables come from tools/make_data.py jp_zoom (ZOOM.INC
 * run on symbols). The part writes longs: on this little-endian host
 * pixel x of a line is byte x ^ 3. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <stdint.h>
#include "part_jplogo.c"

static u8 *rom;
static u8 *mem = (u8 *)0x24000000;
static u8 front[131072];
u32 part_work[PART_WORK_BYTES / 4];
u8 demo_dac[768];
int demo_first = 1;
shared_block g_shared;
u32 split_lo, split_hi, split_from, split_tag;
static int split_rand;
void split_post(u32 kind, u32 a, const void *b, u32 n)
{
    (void)b; (void)a; split_tag = 0x10000;
    static u32 lcg = 1; lcg = lcg * 1103515245u + 12345u;
    u32 k = split_rand ? (lcg >> 16) % (n + 1) : n;
    if (kind != JOB_JPLOGO) { printf("bad job\n"); exit(1); }
    for (u32 u = n; u > k; u--) unit(u - 1);
    split_hi = split_tag | k; split_from = split_tag | k;
}
int mixer_pending(void) { return 0; }
int mixer_poll_piece(void) { return 0; }
static u32 be32(const u8 *p) { return (u32)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static u8 *conv[64];
const u8 *demo_data(u32 i, u32 *size)
{
    const u8 *d = rom + 0x40000, *e = d + 8 + i * 12;
    u32 n = be32(e + 4);
    if (size) *size = n;
    const u8 *p = rom + be32(e);
    if (i == DATA_JPSIN) {
        if (!conv[i]) {
            conv[i] = malloc(n);
            for (u32 k = 0; k < n; k += 2) { conv[i][k] = p[k + 1]; conv[i][k + 1] = p[k]; }
        }
        return conv[i];
    }
    return p;
}
int demo_musplus(void) { return 10; }
void demo_dac_upload(void) {}
void video_flip_request(void) {}
static void do_flip(void) { static u8 tmp[131072]; memcpy(tmp, front, 131072); memcpy(front, mem, 131072); memcpy(mem, tmp, 131072); }
static int flips;
void video_flip_wait(void) { do_flip(); flips++; }
void video_flip(void) { do_flip(); flips++; }
void video_set_palette(const u16 *pal, int first, int n) { (void)pal; (void)first; (void)n; }
void video_fill(u8 c) { memset(mem + IMG_BYTE, c, 64000); }
void video_set_border(u8 c) { memset(mem + BLACK_BYTE, c, 320); }

/* ---- the model ---- */
static const u8 *mrows, *mzoom;         /* data: rows, zoomt + maps (u8) */
static s16 msin[1024];
static int16_t fy1[201], fy2[201], t1[800], t2[800];
static uint8_t want[200][320];
static void model_tables(void)          /* JP.C:135-176, 16-bit ints */
{
    int16_t y1 = 0, y1a = 500, y2 = 399 * 16, y2a = 500, mika = 1, halt = 0, a = 200, la;
    for (int f = 0; f < 200; f++) {
        if (!halt) {
            y1 += y1a; y2 += y2a; y2a += 16;
            if (y2 > 400 * 16) { y2 -= y2a; y2a = (int16_t)(-y2a * mika) / 8; if (mika < 4) mika += 3; }
            y1a += 16;
            la = a; a = (int16_t)((y2 - y1) - 400 * 16);
            if ((a & 0x8000) ^ (la & 0x8000)) y1a = (int16_t)(y1a * 7) / 8;
            y1a += a / 8; y2a -= a / 8;
        }
        if (f > 90) {
            if (y2 >= 399 * 16) { y2 = 400 * 16; halt = 1; } else y2a = 8;
            y1 = y2 - 400 * 16;
        }
        fy1[f] = y1; fy2[f] = y2;
    }
    fy1[200] = fy2[200] = 0;
    for (int i = 0; i < 800; i++) {
        int b = i / 4, c = i & 3, d = 3 - c;
        t1[i] = (int16_t)(fy1[b] * d + fy1[b + 1] * c) / 3;
        t2[i] = (int16_t)(fy2[b] * d + fy2[b + 1] * c) / 3;
    }
}
static void zoomline(uint8_t *out, int r, int a)   /* linezoom(row[..], a) */
{
    if (a > 318 || a < 0) a = 318;      /* (unsigned compare) */
    a &= ~1;
    int k = mzoom[a / 2];
    const u8 *m = mzoom + 160 + k * 256;
    memset(out, 0, 320);
    for (int x = 0; x < 256; x++)
        out[32 + x] = mrows[r * 186 + m[x]];
}
static int my1, my2;
/* the picture after T steps; 0 when the part has ended before */
static void model(int T)
{
    memset(want, 0, sizeof want);
    int y = 400 * 64, a = 64, n = 0;
    int t = T - 2;                      /* :202-205 */
    while (t > 0 && y > 0) { y -= a; a += 6; if (y < 0) y = 0; t--; n++; }
    if (t <= 1 || n == 0) {             /* slide, or its last waitb */
        if (T < 2) y = 400 * 64;
        int st = y / 64;
        for (int oy = 0; oy < 200; oy++)
            if (st + 2 * oy < 400)
                zoomline(want[oy], (st + 2 * oy) >> 1, 184);
        return;
    }
    int frame = t - 1;
    if (frame <= 511) { my1 = t1[frame] / 16; my2 = t2[frame] / 16; }
    int xsc = (400 - (my2 - my1)) / 8;
    for (int oy = 0; oy < 200; oy++) {
        int v = 2 * oy;
        if (v < my1 || v >= my2) continue;
        int b = (int)((long)(v - my1) * 400L / (long)(my2 - my1));
        int aa = 184 + (msin[b * 32 / 25] * xsc + 32) / 64;
        zoomline(want[oy], b >> 1, aa & ~1);
    }
}

int main(int argc, char **argv)
{
    if (argc < 2) return 1;
    split_rand = argc > 2;
    FILE *f = fopen(argv[1], "rb");
    rom = malloc(4 << 20); fread(rom, 1, 4 << 20, f); fclose(f);
    if (mmap((void *)0x24000000, 131072, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) == MAP_FAILED) return 2;
    mrows = demo_data(DATA_JPPIC, 0) + 768;
    mzoom = demo_data(DATA_JPZOOM, 0);
    memcpy(msin, demo_data(DATA_JPSIN, 0), 2048);
    model_tables();
    jplogo_init();
    long T = 0, frames = 0, diff_frames = 0, diff_px = 0;
    int calls = 0, done = 0;
    while (!done) {
        u32 s = calls % 7 == 3 ? 2 : calls % 11 == 5 ? 0 : 1;
        calls++;
        T += s;
        done = jplogo_frame(s);
        if (!flip_pending && !done) continue;   /* (nothing requested) */
        if (flip_pending) { video_flip_wait(); flip_pending = 0; bb ^= 1; }
        frames++;
        model((int)T);
        /* the shown picture through its line table */
        const u16 *lt = (const u16 *)front;
        long d = 0;
        for (int oy = 0; oy < 200; oy++) {
            u32 byte = (u32)lt[IMG_TOP + oy] * 2;
            for (int x = 0; x < 320; x++)
                if (front[byte + (x ^ 3)] != want[oy][x]) d++;
        }
        if (d) { diff_frames++; diff_px += d; if (diff_frames < 5) printf("T %ld phase %d frame %d diff %ld\n", T, phase, frame, d); }
    }
    printf("calls %d, frames %ld, T %ld (part frame %d), frames differing %ld, pixels %ld\n",
           calls, frames, T, frame, diff_frames, diff_px);
    return 0;
}
