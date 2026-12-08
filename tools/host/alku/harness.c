#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include "part_alku.c"
static u8 *rom; static u8 *mem = (u8 *)0x24000000; static u8 front[131072];
u32 part_work[PART_WORK_BYTES / 4];
u8 demo_dac[768];
void demo_dac_upload(void) {}
static u32 be32(const u8 *p) { return (u32)p[0]<<24|p[1]<<16|p[2]<<8|p[3]; }
const u8 *demo_data(u32 i, u32 *size) {
    const u8 *d = rom + 0x40000; const u8 *e = d + 8 + i * 12;
    if (be32(d) != 0x53524431u) { printf("bad magic\n"); exit(1); }
    if (size) *size = be32(e + 4);
    return rom + be32(e);
}
static long t70; int demo_sync(void) { return t70 < 20 ? 0 : 1 + (int)((t70 - 20) / 470); }
static int fpend;
void video_flip_request(void) { fpend = 1; }
static u8 ref_pend[200 * 320], ref_cur[200 * 320];
static void do_flip(void) { static u8 tmp[131072]; memcpy(tmp, front, 131072); memcpy(front, mem, 131072); memcpy(mem, tmp, 131072); fpend = 0; }
void video_flip_wait(void) {}
void video_flip(void) { do_flip(); }
int video_fs_mismatch(void) { return 0; }
void video_fill(u8 c) { memset(mem + IMG_BYTE, c, 64000); }
void video_set_border(u8 c) { memset(mem + BLACK_BYTE, c, 320); }
void video_std_lines(void) { volatile u16 *fb = MARS_FRAMEBUFFER; for (int i = 0; i < 256; i++) { int y = i - IMG_TOP; u32 b = (y >= 0 && y < IMG_H) ? IMG_BYTE + y * IMG_W : BLACK_BYTE; fb[i] = (u16)(b >> 1); } }
/* host is little endian: 16-bit words in the buffer are big endian on the 32X; the
 * code writes u16 values hi<<8|lo meaning byte hi first. Emulate by reading
 * displayed bytes through word order. */
static u8 fbyte(const u8 *b, u32 a) { u16 w = *(const u16 *)(b + (a & ~1u)); return (a & 1) ? (u8)w : (u8)(w >> 8); }
static void compose(u8 *out, int w, int withtext) {
    memset(out, 0, 64000);
    for (int k = 0; k < PIC_H; k++) for (int x = 0; x < 320; x++) {
        u8 v = pic[k * PIC_W + w + x]; int r = k + PIC_TOP - TXT_TOP;
        if (withtext && text_on && r >= 0 && r < TXT_H) v |= ltx[r * 320 + x];
        out[(PIC_TOP + k) * 320 + x] = v; }
}
int main(int argc, char **argv) {
    if (mmap((void *)0x24000000, 131072, PROT_READ|PROT_WRITE, MAP_FIXED|MAP_PRIVATE|MAP_ANONYMOUS, -1, 0) == MAP_FAILED) { perror("mmap"); return 1; }
    FILE *f = fopen(argv[1], "rb"); fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f); rom = malloc(n); fread(rom, 1, n, f); fclose(f);
    int stepmode = argc > 2 ? atoi(argv[2]) : 0; srand(1);
    alku_init();
    /* 32-bit / 16-bit writes from the code: the code writes u32 pixel data in
     * natural big endian layout; on the LE host u32 writes of pic are byte
     * swapped... handled: we only compare via fbyte for u16 layout, so check
     * that the code writes only u16 in ALKU layout (it does) */
    memset(ref_cur, 0, sizeof ref_cur);
    long vbl = 0, bad = 0, off1 = 0, flips = 0, acc = 0; int done = 0, last_done = 0;
    while (!done && vbl < 200000) {
        acc += 7; u32 st = acc / 6; acc -= st * 6;
        if (stepmode && rand() % 50 == 0) st += 1 + rand() % 3;
        t70 += st;
        done = alku_frame(st);
        if (fpend) { compose(ref_pend, st_w[bb], 1); do_flip(); memcpy(ref_cur, ref_pend, 64000); flips++; bb ^= 1; flip_pending = 0; }
        if (done) break;
        /* displayed = front via its line table */
        const u16 *lt = (const u16 *)front; int e = 0;
        for (int y = 0; y < 200; y++) { u32 a = (u32)lt[IMG_TOP + y] * 2; for (int x = 0; x < 320; x++) if (fbyte(front, a + x) != ref_cur[y * 320 + x]) e++; }
        for (int i = 0; i < IMG_TOP; i++) { u32 a = (u32)lt[i] * 2; for (int x = 0; x < 320; x++) if (fbyte(front, a + x)) e++; }
        if (e) { if (bad < 5) printf("vbl %ld: %d px differ (a %d)\n", vbl, e, disp_a); bad++; }
        if (st_w[bb ^ 1] != disp_a) off1++;
        vbl++;
    }
    printf("vbl %ld flips %ld bad %ld off-by-one-shown %ld done %d a %d tptr %d\n", vbl, flips, bad, off1, done, a, tptr);
    long e = 0;
    for (int b = 0; b < 2; b++) { u8 *m = b ? mem : front; const u16 *lt = (const u16 *)m;
        for (int i = 0; i < 224; i++) { int y = i - IMG_TOP; u32 x = (y >= 0 && y < IMG_H) ? IMG_BYTE + y * IMG_W : BLACK_BYTE; if (lt[i] != (u16)(x >> 1)) e++; }
        for (int x = 0; x < 320; x++) if (m[BLACK_BYTE + x]) e++;
        for (int y = 175; y < 200; y++) for (int x = 0; x < 320; x++) if (m[IMG_BYTE + y * 320 + x]) e++; }
    printf("end layout diff %ld\n", e);
    return 0;
}
