/* Host check of sh/part_coman.c against the model of the original
 * (MAIN.C doit + THELOOP.INC with x86 flags; ../coman/model.c): every
 * frame the part shows against the model's screen after that 70 Hz step. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <stdint.h>
#include "part_coman.c"

static u8 *rom;
static u8 *mem = (u8 *)0x24000000;
static u8 front[131072];
u32 part_work[PART_WORK_BYTES / 4];
u8 demo_dac[768];
int demo_first;
volatile vbl_state g_vbl;
int demo_mus_reached(u32 o, u32 r) { (void)o; (void)r; return 1; }
shared_block g_shared;
u32 split_lo, split_hi, split_from, split_tag;
static int split_rand;
void split_post(u32 kind, u32 a, const void *b, u32 n)
{
    (void)b; (void)a; split_tag = 0x10000;
    static u32 lcg = 1; lcg = lcg * 1103515245u + 12345u;
    u32 k = split_rand ? (lcg >> 16) % (n + 1) : n;
    if (kind != JOB_COMAN) { printf("bad job\n"); exit(1); }
    for (u32 u = n; u > k; u--) unit(u - 1, 0);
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
    if (i == 6) {
        if (!conv[i]) {
            conv[i] = malloc(n);
            for (u32 k = 0; k < n; k += 2) { conv[i][k] = p[k + 1]; conv[i][k + 1] = p[k]; }
        }
        return conv[i];
    }
    return p;
}
static int mus = -32;
int demo_musplus(void) { return mus; }
int demo_musplus_reached(int *armed, int lo)
{
    int a = demo_musplus();
    if (a <= lo) { *armed = 1; return 0; }
    if (a < 0) return 1;
    return *armed;
}
void video_flip_request(void) {}
static void do_flip(void) { static u8 tmp[131072]; memcpy(tmp, front, 131072); memcpy(front, mem, 131072); memcpy(mem, tmp, 131072); }
void video_flip_wait(void) {}
void video_flip(void) { do_flip(); }
static u16 cram[256];
void video_set_palette(const u16 *pal, int first, int n) { for (int i = 0; i < n; i++) cram[first + i] = pal[i]; }
void video_fill(u8 c) { memset(mem + IMG_BYTE, c, 64000); }
void video_set_border(u8 c) { memset(mem + BLACK_BYTE, c, 320); }
void video_std_lines(void) {}

/* ---- the model (../coman/model.c) ---- */
typedef struct { int m, bxa, dxa; uint32_t inc; } mblk;
static const mblk MB[] = {
#include "blocks.h"
};
static const short msin[1024] =
#include "sin1024.h"
;
static int16_t mw1[32768], mw2[32768];
static uint8_t vbuf[65536];
static int mtop[160], mcur;
static int16_t xs1, ys1, xs2, ys2;
static void theloop(uint16_t si, uint16_t di, uint16_t bp)
{
    uint32_t eax = 0, ecx = 0xEC00FFFAu, t;
    unsigned cf;
#define AX ((uint16_t)eax)
#define SETAX(v) (eax = (eax & 0xFFFF0000u) | (uint16_t)(v))
    for (int k = 0; k < 128; k++) {
        const mblk *b = &MB[k];
        si += b->m == 1 ? xs1 : xs2;
        di += b->m == 1 ? ys1 : ys2;
        int16_t bx = (int16_t)(mw1[si >> 1] + mw2[di >> 1] + b->bxa);
        if ((int16_t)AX >= bx) goto seeko;
        {
            uint8_t dl = (uint8_t)((uint16_t)(bx + b->dxa) & 0xFF) >> 1;
            for (;;) {
                t = eax + b->inc; cf = t < eax; eax = t; SETAX(AX + cf);
                vbuf[bp] = dl; if (bp / 160 < mtop[mcur]) mtop[mcur] = bp / 160;
                if ((int16_t)AX >= bx) { cf = AX < (uint16_t)bx; goto seek1a; }
                t = eax + b->inc; cf = t < eax; eax = t; SETAX(AX + cf);
                vbuf[(uint16_t)(bp - 160)] = dl; if ((bp - 160) / 160 < mtop[mcur]) mtop[mcur] = (bp - 160) / 160;
                if ((int16_t)AX >= bx) goto seek2a;
                t = eax + b->inc; cf = t < eax; eax = t; SETAX(AX + cf);
                vbuf[(uint16_t)(bp - 320)] = dl; if ((bp - 320) / 160 < mtop[mcur]) mtop[mcur] = (bp - 320) / 160;
                t = ecx + 0x1E000000u; cf = t < ecx; ecx = t;
                ecx = (ecx & 0xFFFF0000u) | (uint16_t)(ecx + cf);
                bp -= 480;
                if ((int16_t)AX >= bx) goto seeko;
            }
        seek2a:
            bp -= 160;
            t = ecx + 0x0A000000u; cf = t < ecx; ecx = t;
        seek1a:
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
static int m_sr = 160, m_frame = 0;
static int16_t m_rot = 0, m_rot2 = 0, m_xwav = 0, m_ywav = 0;
static uint8_t page[2][200][320];
static int m_flip;
/* one 70 Hz frame of the frepeat loop (startrise, frame) */
static void model_tick(int a)
{
    if (a > -30 && a < 0) { if (m_sr < 160) m_sr++; }
    if (m_frame < 400 && m_sr > 0) m_sr--;
    m_frame++;
}
/* one drawn frame's motion and drawing; the page it drew */
static uint8_t (*model_step(void))[320]
{
    m_rot2 += 4;
    m_rot += msin[m_rot2 & 1023] / 15;
    int r = m_rot >> 3;
    int rsin_ = msin[r & 1023], rcos_ = msin[(r + 256) & 1023];
    int rsin2_ = msin[(r + 177) & 1023], rcos2_ = msin[(r + 177 + 256) & 1023];
    int16_t xw = m_xwav, yw = m_ywav;
    for (int a2 = 0; a2 < 160; a2++) {
        int x = a2 - 80, y = 160;
        int16_t xa = (int16_t)(((long)x * rcos_ + (long)y * rsin_) / 256L);
        int16_t ya = (int16_t)(((long)y * rcos2_ - (long)x * rsin2_) / 256L);
        int b = (a2 & 1) * 80 + (a2 >> 1) + 199 * 160;
        xs1 = xa & ~1; ys1 = ya & ~1; xs2 = xs1 * 2; ys2 = ys1 * 2;
        mcur = a2; mtop[a2] = 999;
        theloop((uint16_t)(xw & ~1), (uint16_t)(yw & ~1), (uint16_t)b);
        if (a2 == 80) { m_xwav += xa * 4; m_ywav += ya * 4; }
    }
    m_flip ^= 1;
    /* docopy into the page (offset startrise rows; rows >= 200 not shown) */
    uint8_t (*pg)[320] = page[m_flip];
    for (int yy = 52; yy < 210; yy++) {
        int sy = yy + m_sr;
        if (sy >= 200) break;
        for (int a2 = 0; a2 < 160; a2++) {
            uint8_t v = 0;
            if (yy >= 70) v = vbuf[(60 + yy - 70) * 160 + (a2 & 1) * 80 + (a2 >> 1)];
            pg[sy][2 * a2] = pg[sy][2 * a2 + 1] = v;
        }
    }
    memset(vbuf + 68 * 160, 0, 30 * 160);
    return pg;
}

int main(int argc, char **argv)
{
    if (argc < 2) return 1;
    split_rand = argc > 2;
    FILE *f = fopen(argv[1], "rb");
    rom = malloc(4 << 20); fread(rom, 1, 4 << 20, f); fclose(f);
    if (mmap((void *)0x24000000, 131072, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) == MAP_FAILED) return 2;
    f = fopen("W1DTA.BIN", "rb"); fread(mw1, 2, 32768, f); fclose(f);
    f = fopen("W2DTA.BIN", "rb"); fread(mw2, 2, 32768, f); fclose(f);
    coman_init();
#ifdef COMAN_A
    { long bad = 0; for (int i = 0; i < 32768; i++) { int k1 = (5 * i >> 5) & 1023, k2 = (i >> 4) & 1023;
      if (wt[wt[1024 + k1] + wt[3072 + k2]] != mw2[i]) bad++; }
      printf("w2 check bad %ld, w1 %d %d", bad, wt[-65536 + 5], mw1[5]); puts(""); }
      printf("t %d %d %d %d %d", wt[0], wt[84], wt[179], wt[1024+256], wt[3072+256]); puts("");
#endif
    /* the original's palette (MAIN.C) against the part's */
    long bad_pal = 0;
    for (int i = 0; i < 240; i++) {
        /* recompute */
    }
    mus = -32;
    coman_frame(1);                     /* waiting */
    mus = 0;
    long frames = 0, diff_frames = 0, diff_px = 0, acc = 0;
    int calls = 0;
    for (;;) {
        /* music: 0 for a while, then -29..-1 at the end (the sink), then
         * -7: the end */
        if (m_frame > 3600) mus = -29 + (m_frame - 3600) / 20;
        if (mus > -1) mus = 0;
        u32 vb = calls % 97 == 13 ? 3 : 1;  /* a late frame now and then */
        g_vbl.count += vb;
        acc += 7 * vb;
        u32 s = 0;
        while (acc >= 6) { acc -= 6; s++; }
        calls++;
        int a = demo_musplus();
        int end_before = phase;
        if (coman_frame(s)) break;
        (void)end_before;
        uint8_t (*pg)[320] = 0;
        if (s) {
            for (u32 i = 0; i < s; i++) model_tick(a);
            for (u32 i = 0; i < vb; i++) pg = model_step();
        } else { do_flip(); continue; }
        do_flip();
        frames++;
        long d = 0;
        for (int y = 0; y < 200; y++)
            for (int x = 0; x < 320; x++)
                if (front[IMG_BYTE + y * 320 + x] != pg[y][x]) d++;
        if (d && diff_frames < 3)
            for (int y = 0; y < 200; y++)
                for (int x = 0; x < 320; x += 2)
                    if (front[IMG_BYTE + y * 320 + x] != pg[y][x]) printf("  y %d x %d part %d model %d (vrow %d) mtop %d ctop %d\n", y, x, front[IMG_BYTE + y * 320 + x], pg[y][x], y - 10 - m_sr, mtop[x / 2], ctop[cj.buf][x / 2]);
        if (d) { diff_frames++; diff_px += d; if (diff_frames < 5) printf("frame %ld (step %d sr %d) diff %ld\n", frames, m_frame, m_sr, d); }
    }
    printf("calls %ld, steps %d, frames differing %ld, pixels %ld, sr end %d\n", frames, m_frame, diff_frames, diff_px, m_sr);
#if 0
    printf("blocks run %ld of %ld (%.3f)\n", coman_blocks_run, frames * 160L * 127L, (double)coman_blocks_run / (frames * 160.0 * 127.0));
#endif
    (void)bad_pal;
    return 0;
}
