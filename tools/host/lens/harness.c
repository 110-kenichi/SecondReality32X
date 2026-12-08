/* Host check of sh/part_lens.c: every VBlank, the shown buffer (through its
 * line table) against a reference written from the original / C++ version
 * on one page (lens with dorow3, rotate as C++ rotateC + its planar
 * expansion). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <stdint.h>
#include "part_lens.c"

static u8 *rom;
static u8 *mem = (u8 *)0x24000000;
static u8 front[131072];
u32 part_work[PART_WORK_BYTES / 4];
u8 demo_dac[768];
static int dac_uploads;
static u16 cram[256];
static u16 conv1(int i) { const u8 *c = &demo_dac[i * 3]; return (u16)((c[0] >> 1) | (c[1] >> 1) << 5 | (c[2] >> 1) << 10); }
void demo_dac_upload(void) { dac_uploads++; for (int i = 0; i < 256; i++) cram[i] = conv1(i); }
static long palbad;
u32 split_lo, split_hi, split_from, split_tag;
static int split_rand;
void split_post(u32 kind, u32 a, const void *b, u32 n) {
    (void)kind; (void)b; split_tag = 0x10000;
    static u32 lcg = 1; lcg = lcg * 1103515245u + 12345u; u32 k = split_rand ? (lcg >> 16) % (n + 1) : n;   /* slave: units k..n-1 */
    for (u32 u = n; u > k; u--) job_fn[a](u - 1);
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
    if (i >= 25 && i <= 28) {           /* big-endian s16 tables: host order */
        if (!conv[i]) {
            conv[i] = malloc(n);
            for (u32 k = 0; k < n; k += 2) { conv[i][k] = p[k + 1]; conv[i][k + 1] = p[k]; }
        }
        return conv[i];
    }
    return p;
}
static long t70;
static int mus_script(void)
{
    /* before the part1 wait passes: -10, then -5 (>= -6); later -25 (P2
     * wait), then -15 (>= -20); P3: -10 (never > -4) */
    if (phase <= P1_WAIT) return t70 < 40 ? -10 : -5;
    if (phase == P1 || phase == P2_WAIT) return t70 < 500 ? -25 : -15;
    return -10;
}
int demo_musplus(void) { return mus_script(); }
int demo_musplus_reached(int *armed, int lo)
{
    int a = demo_musplus();
    if (a <= lo) { *armed = 1; return 0; }
    if (a < 0) return 1;
    return *armed;
}
static int fpend;
void video_flip_request(void) { fpend = 1; }
static void do_flip(void) { static u8 tmp[131072]; memcpy(tmp, front, 131072); memcpy(front, mem, 131072); memcpy(mem, tmp, 131072); fpend = 0; }
void video_flip_wait(void) {}
void video_flip(void) { do_flip(); }
void video_set_palette(const u16 *pal, int first, int n) { for (int i = 0; i < n; i++) cram[first + i] = pal[i]; }
void video_fill(u8 c) { memset(mem + IMG_BYTE, c, 64000); }
void video_set_border(u8 c) { memset(mem + BLACK_BYTE, c, 320); }
void video_std_lines(void) { volatile u16 *fb = MARS_FRAMEBUFFER; for (int i = 0; i < 256; i++) { int y = i - IMG_TOP; u32 b = (y >= 0 && y < IMG_H) ? IMG_BYTE + y * IMG_W : BLACK_BYTE; fb[i] = (u16)(b >> 1); } }

/* ---- reference: one page, the original's routines ---- */
static u8 page[65536];
static u8 *ex4;
static int rd16(const u8 *p) { return (s16)(p[0] | p[1] << 8); }
static void r_dorow3(u32 u, int y)
{
    int o = (u16)rd16(ex4 + 4 * y), n = (u16)rd16(ex4 + 4 * y + 2);
    if (!n) return;
    u32 di = (u + (u32)rd16(ex4 + o)) & 0xFFFF;
    for (int k = 0; k < n; k++) { u32 i = (di + (u32)rd16(ex4 + o + 2 + 2 * k)) & 0xFFFF; page[i] = back[i]; }
}
static void r_dorow(const s16 *t, u32 u, int y, u32 m)
{
    u32 o = (u16)t[2 * y] >> 1, n = (u16)t[2 * y + 1];
    if ((s16)n < 4) return;
    u32 di = (u + (u32)t[o]) & 0xFFFF;
    for (u32 k = 0; k < n; k++) page[(di + k) & 0xFFFF] = back[(di + (u32)t[o + 1 + k]) & 0xFFFF] | m;
}
static void r_dorow2(const s16 *t, u32 u, int y, u32 m)
{
    u32 o = (u16)t[2 * y] >> 1, n = (u16)t[2 * y + 1];
    for (u32 k = 0; k < n; k++)
        page[(u + (u32)t[o] + (u32)t[o + 1 + 2 * k]) & 0xFFFF] = back[(u + (u32)t[o] + (u32)t[o + 2 + 2 * k]) & 0xFFFF] | m;
}
static void r_drawlens(int x0, int y0)
{
    s32 u1 = (x0 - lensxs) + (s32)(y0 - lensys) * 320, u2 = (x0 - lensxs) + (s32)(y0 + lensys - 1) * 320;
    int ys = lenshig / 2, ye = lenshig - 1;
    for (int y = 0; y < ys; y++) {
        if (u1 >= 0 && u1 <= 64000) { r_dorow(lens1, u1, y, 0x40); r_dorow2(lens2, u1, y, 0x80); r_dorow2(lens3, u1, y, 0xC0); r_dorow3(u1, y); }
        u1 += 320;
        if (u2 >= 0 && u2 <= 64000) { r_dorow(lens1, u2, ye - y, 0x40); r_dorow2(lens2, u2, ye - y, 0x80); r_dorow2(lens3, u2, ye - y, 0xC0); r_dorow3(u2, ye - y); }
        u2 -= 320;
    }
}
static int rf1[200], rf2[200];   /* the original's wipe, ints kept 16-bit */
static void r_wipe(int n)
{
    for (int c = 0; c < n; c++)
        for (int y = 0; y < 200; y++) {
            int x = (s16)rf1[y] >> 6, o = y * 320 + x;
            if (o >= 0 && o < 64000) page[o] = back[o];
            x = (s16)rf2[y] >> 6; o = y * 320 + x;
            if (o >= 0 && o < 64000) page[o] = back[o];
            rf1[y] = (s16)(rf1[y] + ff1a[y]); rf2[y] = (s16)(rf2[y] + ff2a[y]);
        }
}
/* C++ rotateC (Parts/LENS/LENS_MAIN.cpp), its call rotateC(x, y, ya, xa) */
static u8 zbuf[320 * 200];
static void r_rotate(int x, int y, int xa_, int ya_)
{
    int xa = ya_, ya = xa_;                 /* C++ passes them swapped */
    int32_t xpos = (int32_t)x << 16, ypos = (int32_t)y << 16;
    int32_t Xadd = ((int32_t)(int16_t)ya) << 6, Yadd = ((int32_t)(int16_t)xa) << 6;
    u8 *src = rotpic;
    { int32_t ecx = Xadd < 0 ? -Xadd : Xadd, edx = Yadd < 0 ? -Yadd : Yadd;
      if (ecx > edx) { src = rotpic90; int32_t t = Xadd; Xadd = -Yadd; Yadd = t; int32_t tx = xpos, ty = ypos; xpos = -ty; ypos = tx; } }
    uint16_t ma_lo[40], ma_hi[40], mb_lo[40], mb_hi[40];
    { uint16_t si = 0, di = 0; uint8_t al = 0, ah = 0;
      uint16_t cx = Yadd & 0xFFFF, dx = Xadd & 0xFFFF; uint8_t bl = (uint32_t)Yadd >> 16, bh = (uint32_t)Xadd >> 16;
      bh = (uint8_t)(-(int8_t)bh); { uint16_t o = dx; dx = (uint16_t)(0u - dx); if (o) bh = (uint8_t)(bh - 1u); }
      for (int i = 0; i < 40; i++) {
        uint16_t *dst[4] = { &ma_lo[i], &mb_lo[i], &ma_hi[i], &mb_hi[i] };
        for (int q = 0; q < 4; q++) {
            uint32_t t = (uint32_t)si + cx; si = t; uint8_t c = t >> 16; al = al + bl + c;
            t = (uint32_t)di + dx; di = t; c = t >> 16; ah = ah + bh + c;
            *dst[q] = al | ah << 8;
        }
      } }
    Xadd = (int32_t)((uint32_t)Xadd * 307u) >> 8; Yadd = (int32_t)((uint32_t)Yadd * 307u) >> 8;
    static u8 planar[160 * 100]; u8 *dst = planar;
    for (int row = 0; row < 100; row++) {
        ypos += Yadd; xpos += Xadd;
        uint16_t base = (((uint32_t)ypos >> 8) & 0xFF00u) | (((uint32_t)xpos >> 16) & 0xFFu);
        for (int i = 0; i < 40; i++) {
            *dst++ = src[(uint16_t)(base + ma_lo[i])]; *dst++ = src[(uint16_t)(base + ma_hi[i])];
            *dst++ = src[(uint16_t)(base + mb_lo[i])]; *dst++ = src[(uint16_t)(base + mb_hi[i])];
        }
    }
    const u8 *s = planar; u8 *d = zbuf;
    for (int ly = 0; ly < 100; ly++) {
        for (int rep = 0; rep < 2; rep++) {
            const u8 *ls = s;
            for (int i = 0; i < 40; i++) { *d++ = ls[0]; *d++ = ls[0]; *d++ = ls[2]; *d++ = ls[2]; *d++ = ls[1]; *d++ = ls[1]; *d++ = ls[3]; *d++ = ls[3]; ls += 4; }
        }
        s += 160;
    }
}

static u8 ref_next[64000], ref_cur[64000];
static int ref_p3_next, ref_p3_cur;

static u8 shown(u32 a, int p3)
{
    if (!p3) return front[a];
    u32 w = *(const u32 *)(front + (a & ~3u));
    return (u8)(w >> (24 - 8 * (a & 3)));
}

int main(int argc, char **argv)
{
    if (mmap((void *)0x24000000, 131072, PROT_READ | PROT_WRITE, MAP_FIXED | MAP_PRIVATE | MAP_ANONYMOUS, -1, 0) == MAP_FAILED) { perror("mmap"); return 1; }
    FILE *f = fopen(argv[1], "rb"); fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f); rom = malloc(n); fread(rom, 1, n, f); fclose(f);
    f = fopen(argv[2], "rb"); ex4 = malloc(6252); fread(ex4, 1, 6252, f); fclose(f);
    int jitter = argc > 3 ? atoi(argv[3]) : 0; srand(2); split_rand = argc > 4;
    for (int k = 0; k < 2; k++) { video_std_lines(); do_flip(); }   /* video_init */
    lens_init();
    memset(page, 0, sizeof page);
    for (int y = 0; y < 200; y++) rf1[y] = rf2[y] = w1[y];
    long acc = 0, vbl = 0, bad = 0, badp[8] = {0}, flips = 0, maxd = 0;
    int done = 0;
    while (!done && vbl < 100000) {
        acc += 7; u32 s = acc / 6; acc -= s * 6;
        if (jitter && rand() % 40 == 0) s += 1;
        t70 += s;
        int ph = phase, f0 = frame, sf = steps_first;
        done = lens_frame(s);
        if (!pal_pending) for (int i = 0; i < 256; i++) if (cram[i] != conv1(i)) { palbad++; break; }
        if (fpend) {
            /* what the part just drew, done to the reference page */
            if (ph == P1) {
                int nn = 0, ff = sf ? f0 : f0;
                for (int k = ff; k < frame; k++) if (k < 80) nn += 6;
                if (!sf) r_wipe(nn);
                memcpy(ref_next, page, 64000); ref_p3_next = 0;
            } else if (ph == P2_WAIT) {
                memcpy(ref_next, page, 64000); ref_p3_next = 0;
            } else if (ph == P2) {
                int x = path1[frame * 2], y = path1[frame * 2 + 1];
                r_drawlens(x, y);
                memcpy(ref_next, page, 64000); ref_p3_next = 0;
            } else if (ph == P3) {
                const s16 *p = path2 + frame * 4;
                r_rotate(p[0], p[1], p[2], p[3]);
                memcpy(ref_next, zbuf, 64000); ref_p3_next = 1;
            }
            do_flip(); bb ^= 1; flip_pending = 0; flips++;
            memcpy(ref_cur, ref_next, 64000); ref_p3_cur = ref_p3_next;
        }
        if (done) break;
        if (flips >= 1 && phase != P_START) {
            const u16 *lt = (const u16 *)front; long e = 0;
            for (int y = 0; y < 200; y++) { u32 a = (u32)lt[IMG_TOP + y] * 2; for (int x = 0; x < 320; x++) if (shown(a + x, ref_p3_cur) != ref_cur[y * 320 + x]) e++; }
            if (e) { if (bad < 5) printf("vbl %ld phase %d frame %d: %ld px differ\n", vbl, phase, frame, e); bad++; badp[phase]++; if (e > maxd) maxd = e; }
        }
        vbl++;
    }
    printf("vbl %ld flips %ld bad %ld (P1 %ld P2 %ld P3 %ld) max %ld done %d phase %d frame %d uploads %d\n",
           vbl, flips, bad, badp[P1], badp[P2], badp[P3], maxd, done, phase, frame, dac_uploads);
    const u16 *lt = (const u16 *)front; long e = 0;
    for (int i = 0; i < 224; i++) { int y = i - IMG_TOP; u32 x = (y >= 0 && y < IMG_H) ? IMG_BYTE + y * IMG_W : BLACK_BYTE; if (lt[i] != (u16)(x >> 1)) e++; }
    printf("end line table diff %ld, palette %d, pal mismatches %ld\n", e, demo_dac[0], palbad);
    return 0;
}
