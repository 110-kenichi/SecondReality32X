/* Host check of sh/part_cred.c against a model of the C++ version's
 * screenin (Parts/CREDITS/CREDITS_MAIN.cpp :82-138, reconstitute_split
 * :23-43) on its 320x400 screen with the full 32-row font (FONA.INC),
 * shown here as display line r = the 400-line screen's line 2 r, the text
 * rows as the 2-line box filter of the pair holding it. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <stdint.h>
#include "part_cred.c"

static u8 *rom;
static u8 *mem = (u8 *)0x24000000;
static u8 front[131072];
u32 part_work[PART_WORK_BYTES / 4];
u8 demo_dac[768];
int demo_first = 1;
static u32 be32(const u8 *p) { return (u32)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static u8 *conv;
const u8 *demo_data(u32 i, u32 *size)
{
    const u8 *d = rom + 0x40000, *e = d + 8 + i * 12;
    u32 n = be32(e + 4);
    if (size) *size = n;
    const u8 *p = rom + be32(e);
    if (i == DATA_CRFONT) {
        if (!conv) {
            conv = malloc(n); memcpy(conv, p, n);
            for (u32 k = 0; k < 512; k += 2) { conv[k] = p[k + 1]; conv[k + 1] = p[k]; }
        }
        return conv;
    }
    return p;
}
static u8 dac_seen[768]; static int uploads;
void demo_dac_upload(void) { memcpy(dac_seen, demo_dac, 768); uploads++; }
void video_flip_request(void) {}
static void do_flip(void) { static u8 tmp[131072]; memcpy(tmp, front, 131072); memcpy(front, mem, 131072); memcpy(mem, tmp, 131072); }
void video_flip_wait(void) { do_flip(); }
void video_flip(void) { do_flip(); }
void video_set_palette(const u16 *pal, int first, int n) { (void)pal; (void)first; (void)n; }
void video_fill(u8 c) { memset(mem + IMG_BYTE, c, 64000); }
void video_set_border(u8 c) { memset(mem + BLACK_BYTE, c, 320); }

/* ---- the model ---- */
static u8 font[32][1500];
static int mfp[256], mfw[256];
static const char *mtext[21] = {   /* CREDITS_MAIN.cpp :229-336 */
 "GRAPHICS - MARVEL\0" "MUSIC - SKAVEN\0" "CODE - WILDFIRE\0",
 "GRAPHICS - MARVEL\0" "MUSIC - SKAVEN\0" "CODE - PSI\0" "OBJECTS - WILDFIRE\0",
 "GRAPHICS - MARVEL\0" "MUSIC - SKAVEN\0" "CODE - WILDFIRE\0" "ANIMATION - TRUG\0",
 "\0GRAPHICS - PIXEL\0",
 "GRAPHICS - PIXEL\0" "MUSIC - PURPLE MOTION\0" "CODE - PSI\0",
 "\0MUSIC - PURPLE MOTION\0" "CODE - TRUG\0",
 "\0MUSIC - PURPLE MOTION\0" "CODE - PSI\0",
 "\0MUSIC - PURPLE MOTION\0" "CODE - PSI\0",
 "\0GRAPHICS - PIXEL\0" "MUSIC - PURPLE MOTION\0",
 "GRAPHICS - PIXEL\0" "MUSIC - PURPLE MOTION\0" "CODE - TRUG\0" "RENDERING - TRUG\0",
 "SKETCH - SKAVEN\0" "GRAPHICS - PIXEL\0" "MUSIC - PURPLE MOTION\0" "CODE - PSI\0",
 "SKETCH - SKAVEN\0" "GRAPHICS - PIXEL\0" "MUSIC - PURPLE MOTION\0" "CODE - PSI\0",
 "\0MUSIC - PURPLE MOTION\0" "CODE - WILDFIRE\0",
 "\0MUSIC - PURPLE MOTION\0" "CODE - WILDFIRE\0",
 "\0MUSIC - PURPLE MOTION\0" "CODE - PSI\0",
 "GRAPHICS - PIXEL\0" "MUSIC - PURPLE MOTION\0" "CODE - TRUG\0" "RENDERING - TRUG\0",
 "\0MUSIC - PURPLE MOTION\0" "CODE - PSI\0",
 "GRAPHICS - MARVEL\0" "MUSIC - PURPLE MOTION\0" "CODE - PSI\0",
 "MUSIC - SKAVEN\0" "CODE - PSI\0" "WORLD - TRUG\0",
 "GRAPHICS - PIXEL\0" "MUSIC - SKAVEN\0",
 "GRAPHICS - PIXEL\0" "MUSIC - SKAVEN\0" "CODE - WILDFIRE\0",
};
static void minit(void)
{
    const char *o = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789/?!:,.\"()+-";
    int x, y, b;
    for (x = 0; x < 1500 && *o;) {
        while (x < 1500) { for (y = 0; y < 32; y++) if (font[y][x]) break; if (y != 32) break; x++; }
        b = x;
        while (x < 1500) { for (y = 0; y < 32; y++) if (font[y][x]) break; if (y == 32) break; x++; }
        mfp[(int)*o] = b; mfw[(int)*o] = x - b; o++;
    }
    mfp[32] = 1500 - 32; mfw[32] = 8;
}
static u8 bottom[200][320], top[100][320], want[200][320];
static void mprt(int x, int y, const char *t)
{
    while (*t) {
        int x2w = mfw[(int)*t] + x, sx = mfp[(int)*t], x2;
        for (x2 = x; x2 < x2w; x2++) { for (int y2 = y; y2 < y + 32; y2++) bottom[y2][x2] = font[y2 - y][sx]; sx++; }
        x = x2 + 2; t++;
    }
}
static const char *mprtc(int x, int y, const char *txt)
{
    int w = 0; const char *t = txt;
    while (*t) w += mfw[(int)*t++] + 2;
    mprt(x - w / 2, y, txt);
    return t + 1;
}
/* event stream: kind 0 = screenin's start (black), 1 = a shown state */
typedef struct { u8 kind, pic; s16 v, h; } ev;
static ev evs[20000]; static int nev;
static void mevents(void)
{
    for (int p = 0; p < 21; p++) {
        evs[nev++] = (ev){0, p, 0, 0};
        int y, v, a;
        ev last = {0};
        for (y = 200 * 128; y > 0; y = y * 12L / 13) { last = (ev){1, p, y / 128, 320 - (320 - y / 80)}; evs[nev++] = last; }
        for (a = 0; a < 200; a++) evs[nev++] = last;
        for (y = 0, v = 0; y < 128 * 200; y = y + v, v += 15) evs[nev++] = (ev){1, p, y / 128, 320 - (320 + y / 80)};
    }
}
static int cur_pic = -1;
static void mshow(ev e)
{
    memset(want, 0, sizeof want);
    if (e.kind == 0) return;
    if (e.pic != cur_pic) {
        cur_pic = e.pic;
        memset(bottom, 0, sizeof bottom);
        const char *t = mtext[e.pic]; int y = 16;
        while (*(t = mprtc(160, y, t))) y += 42;
    }
    const u8 *px = demo_data(DATA_CRPICS, 0) + e.pic * 16784 + 784;
    memset(top, 0, sizeof top);
    for (int r = 0; r < 100; r++) for (int c = 0; c < 160; c++) {
        int x = 80 + c + e.h;            /* memcpy shifted by horizontal */
        if (x >= 0 && x < 320) top[r][x] = px[r * 160 + c] + 16;
    }
    for (int r = 0; r < 200; r++) for (int x = 0; x < 320; x++) {
        if (r < 100) { want[r][x] = top[r][x]; continue; }
        int i = 2 * r - 200 - e.v;
        if (i < 0) continue;
        int i0 = i & ~1;
        want[r][x] = (u8)((bottom[i0][x] + bottom[i0 + 1][x] + 1) >> 1);
    }
}

int main(int argc, char **argv)
{
    if (argc < 3) return 1;
    FILE *f = fopen(argv[1], "rb");
    rom = malloc(4 << 20); fread(rom, 1, 4 << 20, f); fclose(f);
    f = fopen(argv[2], "rb"); fread(font, 1, sizeof font, f); fclose(f);
    if (mmap((void *)0x24000000, 131072, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) == MAP_FAILED) return 2;
    minit(); mevents();
    cred_init();
    int k = 0, mfresh = 0, calls = 0, done = 0;
    long frames = 0, dfr = 0, dpx = 0, palbad = 0;
    ev curr = {0};
    while (!done) {
        u32 s = calls % 7 == 3 ? 2 : calls % 11 == 5 ? 0 : 1;
        if (argc > 3 && calls % 5 == 1) s = 3;
        calls++;
        done = cred_frame(s);
        /* the model */
        if (mfresh && s) { s = 1; mfresh = 0; }
        for (u32 i = 0; i < s && k < nev; i++) {
            curr = evs[k++];
            if (curr.kind == 0) {
                mfresh = 1; i = s;
                /* palette: MAIN.C init + setpalette */
                const u8 *pal = demo_data(DATA_CRPICS, 0) + curr.pic * 16784 + 16;
                u8 m[768]; memcpy(m, pal, 768); memmove(m + 48, pal, 768 - 48);
                for (int a = 0; a < 10; a++) m[a*3] = m[a*3+1] = m[a*3+2] = 7 * a;
                if (memcmp(m, dac_seen, 768)) palbad++;
            }
        }
        if (k >= nev && !done) { printf("model ended first\n"); }
        if (!flip_pending && !done) continue;
        if (flip_pending) { video_flip_wait(); flip_pending = 0; bb ^= 1; }
        frames++;
        mshow(curr);
        const u16 *lt = (const u16 *)front;
        long d = 0;
        for (int oy = 0; oy < 200; oy++) {
            u32 byte = (u32)lt[IMG_TOP + oy] * 2;
            for (int x = 0; x < 320; x++)
                if (front[byte + x] != want[oy][x]) d++;
        }
        if (d) { dfr++; dpx += d; if (dfr < 6) printf("call %d ev %d kind %d pic %d v %d h %d diff %ld\n", calls, k, curr.kind, curr.pic, curr.v, curr.h, d); }
    }
    printf("calls %d frames %ld events %d/%d differing frames %ld pixels %ld palette bad %ld uploads %d\n",
           calls, frames, k, nev, dfr, dpx, palbad, uploads);
    return 0;
}
