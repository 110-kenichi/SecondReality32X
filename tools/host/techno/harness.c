/* Host check of sh/part_techno.c against a model of the original
 * (reference/SecondReality/TECHNO: KOE.C, KOEA.ASM, KOEB.ASM, POLYCLIP.ASM)
 * run on an emulated VGA (4 planes of 64 KB, DAC, CRTC start latched at
 * the waitb, offset / pel / palette / VRAM as at the frame's end).
 * The model drives: each waitb records the frame that ends; record() runs
 * one port call (techno_frame(1) at the same music clock) and compares
 * the port's shown picture (front buffer through its line table and the
 * dot shift, CRAM) with the model's (DAC >> 1), border included.
 * Data for the model: _CIRCLE.OBK / _CIRCLE2.OBK (te/ext.py, the C++
 * version's arrays = the bytes in the .OBK), SIN1024.INC; TROLL: the
 * port's 200-line picture (the filter is checked elsewhere). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <stdint.h>
#include "part_techno.c"

/* ---------------- host side of the port ---------------- */
static u8 *rom;
static u8 *mem = (u8 *)0x24000000;
static u8 front[131072];
static u16 cram[256];
u32 part_work[PART_WORK_BYTES / 4];
u8 demo_dac[768];
int demo_first = 0;
shared_block g_shared;
u16 host_sft, host_fillen, host_filadr = 0xFFFF, host_fildat;
u16 host_fbctl(void)
{
    if (host_filadr != 0xFFFF) {
        for (u32 w = host_filadr; w <= (u32)host_filadr + host_fillen; w++) {
            mem[(2 * w) ^ 3] = host_fildat >> 8;
            mem[(2 * w + 1) ^ 3] = host_fildat & 255;
        }
        host_filadr = 0xFFFF;
    }
    return 0;
}
u32 split_lo, split_hi, split_from, split_tag;
static int split_rand;
int techno_vars;
long chits, cmiss;
void split_post(u32 kind, u32 a, const void *b, u32 n)
{
    (void)b; split_tag = 0x10000;
    static u32 lcg = 1; lcg = lcg * 1103515245u + 12345u;
    u32 k = split_rand ? (lcg >> 16) % (n + 1) : n;
    if (kind != JOB_TECHNO) { printf("bad job\n"); exit(1); }
    for (u32 u = n; u > k; u--) (a == 1 ? koe_unit_p : doit_unit_p)((u - 1) | 256);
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
    const u8 *p = rom + (be32(e) & 0xFFFFFF);
    u32 from = i == 45 || i == 46 ? 0 : i == 48 ? 768 : n;
    if (from < n) {
        if (!conv[i]) {
            conv[i] = malloc(n);
            memcpy(conv[i], p, n);
            for (u32 k = from; k + 3 < n; k += 4) {
                conv[i][k] = p[k + 3]; conv[i][k + 1] = p[k + 2];
                conv[i][k + 2] = p[k + 1]; conv[i][k + 3] = p[k];
            }
        }
        return conv[i];
    }
    return p;
}
/* fake music: 5 clocks a row, 64 rows an order from 20; musplus -20..19
 * in the first 40 of every 500 clocks, else -32; ticks 5/7 a clock */
static int clk, tick_one;
static u32 tick(int c) { return tick_one ? (u32)c : (u32)(c * 5 / 7); }
u32 demo_mus_pos(void) { int r = clk / 5; return (u32)((20 + r / 64) << 8 | (r % 64)); }
int demo_musplus(void) { int m = clk % 500; return m < 40 ? m - 20 : -32; }
void demo_dac_upload(void)
{
    for (int i = 0; i < 256; i++) {
        const u8 *c = &demo_dac[i * 3];
        cram[i] = (u16)((c[0] >> 1) | (c[1] >> 1) << 5 | (c[2] >> 1) << 10);
    }
}
void video_flip_request(void) {}
static void do_flip(void) { static u8 tmp[131072]; memcpy(tmp, front, 131072); memcpy(front, mem, 131072); memcpy(mem, tmp, 131072); }
void video_flip_wait(void) { do_flip(); }
void video_flip(void) { do_flip(); }
void video_set_palette(const u16 *pal, int first, int n) { for (int i = 0; i < n; i++) cram[first + i] = pal[i]; }

/* ---------------- the model: VGA ---------------- */
static u8 vp[4][65536];
static int unchained;                   /* mode 13h + inittwk (TROLL) */
static u16 crtc_start, lat;             /* CRTC 0Ch/0Dh; latched */
static int rowbytes, pelr, mapmask = 15, overscan;
static u8 dac[768];
static int valid, fresh, port_done, model_end;
static long frames, bad_frames, bad_px, bad_border, first_bad = -1;
static const char *stage = "";
static long stage_bad[16]; static int stage_no;
static int mcurpal, mlasta;
static u8 tpage[200 * 640 + 2048];      /* TROLL: 640-pixel rows */

static void vw(u32 a, u8 v)
{
    for (int p = 0; p < 4; p++)
        if (mapmask >> p & 1)
            vp[p][a & 0xFFFF] = v;
}
static void setpal(int first, const u8 *p, int nbytes)
{
    for (int i = 0; i < nbytes; i++)
        dac[first * 3 + i] = p[i];
}
static u16 rgb(int c) { const u8 *d = &dac[c * 3]; return (u16)((d[0] >> 1) | (d[1] >> 1) << 5 | (d[2] >> 1) << 10); }

static void record(void)
{
    clk = clk;
    g_shared.s_tick_count = tick(clk);
    int r = techno_frame(1);
    apply_pending();
    frames++;
    if (r && !model_end) { printf("port ended at clock %d before the model (%s)\n", clk, stage); exit(1); }
    if (model_end && !r) { printf("model ended at clock %d, port not (%s, phase %d)\n", clk, stage, phase); }
    if (!valid)
        return;
    long d = 0, db = 0;
    const u16 *lt = (const u16 *)front;
    for (int line = 0; line < 224; line++) {
        int y = line - IMG_TOP;
        u32 b0 = (u32)lt[line] * 2 + host_sft;
        for (int x = 0; x < 320; x++) {
            u16 pc = cram[front[(b0 + x) & 0x1FFFF ^ 3]], mc;
            if (y < 0 || y >= 200) {
                mc = rgb(overscan);
                if (pc != mc) db++;
                continue;
            }
            if (unchained) {
                u32 a = (u32)lat * 4 + (u32)(pelr / 2) + (u32)y * 640 + (u32)x;
                mc = rgb(tpage[a]);
            } else {
                u32 px = (u32)pelr + (u32)x;
                u32 a = (u32)lat + (u32)y * (u32)rowbytes + px / 8;
                int bit = 7 - (int)(px & 7), c = 0;
                for (int p = 0; p < 4; p++)
                    c |= (vp[p][a & 0xFFFF] >> bit & 1) << p;
                mc = rgb(c);
            }
            if (pc != mc) {
                d++;
                if (getenv("DBG") && atoi(getenv("DBG")) == clk && (d < 4 || d % 60 == 0))
                    printf("  x %d y %d port %d (%04x) model %04x tpage %d\n", x, y,
                           front[(b0 + x) & 0x1FFFF ^ 3], pc, mc,
                           unchained ? tpage[(u32)lat * 4 + (u32)(pelr / 2) + (u32)y * 640 + (u32)x] : -1);
            }
        }
    }
    if ((d || db) && getenv("DBG") && atoi(getenv("DBG")) == clk) {
        printf("dbg clock %d: lat %04x pel %d rowbytes %d sft %d lt[12] %d troll_x %d d_xpos %d disp_page %d dk %d curpal %d mcurpal %d\n",
               clk, lat, pelr, rowbytes, host_sft, lt[12], troll_x, d_xpos, disp_page, dk, curpal, mcurpal);
        for (int i = 0; i < 16; i++) printf("%04x/%04x ", cram[i], rgb(i));
        printf("\n");
    }
    if (d || db) {
        bad_frames++; bad_px += d; bad_border += db; stage_bad[stage_no]++;
        if (first_bad < 0) first_bad = clk;
        static int shown;
        if (shown++ < 30)
            printf("clock %d (%s) phase %d: %ld pixels, %ld border\n", clk, stage, phase, d, db);
    }
}

static void waitb(void)
{
    if (fresh)
        fresh = 0;
    else {
        record();
        clk++;
    }
    lat = crtc_start;
}
/* while (!cond) ; */
#define BUSY(cond) do { if (!(cond)) { do { record(); clk++; } while (!(cond)); fresh = 1; } } while (0)

static int16_t msin[1024];
static u8 circ[24000], circ2[8000];
static u32 mt0;
static s32 getmframe(void) { return (s32)(tick(clk) - mt0); }
static int musrow(void) { return (int)(demo_mus_pos() & 0xFF); }
static const u8 flip8t(u8 v) { u8 r = 0; for (int i = 0; i < 8; i++) if (v >> i & 1) r |= 0x80 >> i; return r; }

/* KOEA/KOEB init_interference's page (plane mask 4: _CIRCLE2, then planes
 * 0..2: _CIRCLE), copies of plane 2 into circles[0..7] (rotate1) */
static u8 circles[8][32768];
static void bltline(u32 di, const u8 *s, int ch, int cl, int rev)
{
    for (; cl; cl--, ch <<= 1, s += 40) {
        mapmask = ch;
        for (int j = 0; j < 40; j++)
            vw(di + j, rev ? flip8t(s[39 - j]) : s[j]);
    }
}
static void rotate1(const u8 *src, u8 *dst)
{
    int cf = 0;                         /* xor si,si */
    for (int si = 32; si < 32 + 997 * 32; si++) {
        int nc = src[si] & 1;
        dst[si] = (u8)(src[si] >> 1 | cf << 7);
        cf = nc;
    }
}
static void init_interference(void)
{
    rowbytes = 80;                      /* CRTC 13h = 28h */
    for (int y = 0; y < 200; y++) {
        u32 di = (u32)y * 80, bp = 80u * 399 - (u32)y * 80;
        bltline(di, circ2 + y * 40, 4, 1, 0);
        bltline(di + 40, circ2 + y * 40, 4, 1, 1);
        bltline(bp, circ2 + y * 40, 4, 1, 0);
        bltline(bp + 40, circ2 + y * 40, 4, 1, 1);
    }
    memcpy(circles[0], vp[2], 32000);   /* read map 2 */
    for (int k = 0; k < 7; k++)
        rotate1(circles[k], circles[k + 1]);
    for (int y = 0; y < 200; y++) {
        u32 di = (u32)y * 80, bp = 80u * 399 - (u32)y * 80;
        bltline(di, circ + y * 120, 1, 3, 0);
        bltline(di + 40, circ + y * 120, 1, 3, 1);
        bltline(bp, circ + y * 120, 1, 3, 0);
        bltline(bp + 40, circ + y * 120, 1, 3, 1);
    }
}

static int8_t power0[16][256];

static void koeb(void)                  /* _dointerference2 */
{
    /* resetmode13 */
    waitb();
    memset(dac, 0, 768);
    valid = 1;
    waitb();
    memset(vp, 0, sizeof vp);           /* int 10h, mode 0Dh */
    unchained = 0; crtc_start = 0; rowbytes = 40; pelr = 0; overscan = 255;
    memset(dac, 0, 768);
    init_interference();
    static const u8 pal0[48] = { 0, 30, 40, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
                                 0, 30, 40, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
    u8 pal[96] = { 0 };
    int palanimc = 0, palfader = 0, patdir = -3, fc = 0, scrnposl = 0;
    for (;;) {
        waitb();
        pelr = scrnposl;
        setpal(0, pal, 48);
        int si = palanimc + patdir;
        if (si < 0) si = 21;
        if ((unsigned)si >= 24) si = 0;
        palanimc = si;
        palfader += 2;
        if ((unsigned)palfader >= 512) palfader = 512;
        for (int h = 0; h < 2; h++)
            for (int i = 0; i < 24; i++) {
                int v = pal0[palanimc + i], o;
                if (palfader > 256) { o = v + palfader - 256; if (o >= 64) o = 63; }
                else o = (v * palfader) >> 8;
                pal[h * 24 + i] = (u8)o;
            }
        setpal(0, pal, 48);
        /* MOVE: sizefade 0 */
        int scrnx = 160, scrny = 100;
        scrnposl = scrnx & 7;
        crtc_start = (u16)(80 * scrny + (scrnx >> 3));
        if (++fc == 256)
            break;
    }
}

static void koea(void)                  /* initinterference + dointerference */
{
    init_interference();
    static const u8 lv1[16] = { 30, 60, 50, 40, 30, 20, 10, 0, 30, 60, 50, 40, 30, 20, 10, 0 };
    static const u8 lv2[16] = { 0, 10, 20, 30, 40, 50, 60, 30, 0, 10, 20, 30, 40, 50, 60, 30 };
    u8 pal1[48], pal2[48];
    for (int i = 0; i < 16; i++) {
        pal1[3 * i] = lv1[i]; pal1[3 * i + 1] = (u8)(lv1[i] * 8 / 9); pal1[3 * i + 2] = lv1[i];
        pal2[3 * i] = lv2[i]; pal2[3 * i + 1] = (u8)(lv2[i] * 7 / 9); pal2[3 * i + 2] = lv2[i];
    }
    int fc = 0, palanimc = 0, scrnpos = 0, scrnposl = 0, scrnrot = 0, sinurot = 0,
        overrot = 211, overx = 0, overya = 0, patdir = 0, sinuspower = 0, powercnt = 0;
    for (;;) {
        waitb();
        pelr = scrnposl;
        int si = palanimc + patdir;
        if (si < 0) si = 21;
        if ((unsigned)si >= 24) si = 0;
        palanimc = si;
        setpal(0, pal1 + palanimc, 24);
        setpal(8, pal2 + palanimc, 24);
        mapmask = 8;
        sinurot = (sinurot + 14) & 2047;
        int bp = sinurot;
        for (int y = 0; y < 200; y++) {
            bp = (bp + 18) & 2047;
            int16_t bx = (int16_t)(msin[bp / 2] >> 3);
            int d = power0[sinuspower][bx & 255];
            int16_t ax = (int16_t)(d - scrnposl + overx);
            int k = 7 - (ax & 7);
            int16_t src = (int16_t)(y * 80 + (ax >> 3) + overya);
            if (src < 0 || src + 44 > 32000) { printf("overlay read out of range\n"); exit(1); }
            for (int b = 0; b < 44; b++)
                vw((u32)(u16)(scrnpos + y * 80 + b), circles[k][src + b]);
        }
        /* MOVE */
        int r = musrow() & 7;
        if (r == 0) patdir = -3;
        if (r == 4) patdir = -3;
        scrnrot = (scrnrot + 5) & 1023;
        int scrnx = (msin[scrnrot] >> 2) + 160;
        int scrny = (msin[(scrnrot + 256) & 1023] >> 2) + 100;
        overrot = (overrot + 7) & 1023;
        overx = (msin[overrot] >> 2) + 160;
        overya = (u16)(((msin[(overrot + 256) & 1023] >> 2) + 100) * 80);
        scrnposl = scrnx & 7;
        scrnpos = (u16)(80 * scrny + (scrnx >> 3));
        crtc_start = (u16)scrnpos;
        if ((unsigned)fc >= 70 * 5) {
            if (++powercnt >= 16) {
                powercnt = 0;
                if (sinuspower < 15) sinuspower++;
            }
        }
        fc++;
        if ((u32)(u16)getmframe() >= 925)
            break;
    }
}

static int flpal1[48];
static void flash(int i)
{
    if (i == -2) return;
    if (i == -1) { for (int a = 0; a < 48; a++) flpal1[a] = dac[a]; return; }
    u8 p[48];
    for (int a = 0; a < 48; a++) p[a] = (u8)((flpal1[a] * (256 - i) + 63 * i) >> 8);
    waitb();
    setpal(0, p, 48);
}

/* KOE.C pal[16][48] and waitborder */
static u8 kpal[16 * 48];
static int mwaitborder(void)
{
    int a = musrow();
    if (a != mlasta) {
        mlasta = a;
        if ((a & 7) == 7) mcurpal = 15;
    }
    waitb();
    setpal(0, kpal + 48 * mcurpal, 48);
    if (mcurpal) mcurpal--;
    return 1;
}

/* POLYCLIP.ASM */
typedef struct { int16_t x, y; } P;
static P mc1, mc2, mclip2[32], mpoly[32], mpolyi[16];
static int mpolysides;
static void clipmacro(int16_t *v1, int16_t v2, int16_t *w1, int16_t w2, int16_t wl)
{
    int16_t cx = (int16_t)(w2 - *w1);
    if (cx) {
        int16_t bp = (int16_t)(wl - *w1), ax = (int16_t)(v2 - *v1);
        int32_t p = (int32_t)ax * bp;
        int32_t q = p / cx;
        if (q < -32768 || q > 32767) { printf("idiv overflow\n"); exit(1); }
        *v1 = (int16_t)((int16_t)q + *v1);
    }
    *w1 = wl;
}
static int cliplinex(void)
{
    int bl = 0, bh = 0;
    if (mc1.x < 0) bl |= 1;
    if (mc1.x > 319) bl |= 2;
    if (mc2.x < 0) bh |= 1;
    if (mc2.x > 319) bh |= 2;
    if (bl & bh) return 1;
    if (bl & 1) clipmacro(&mc1.y, mc2.y, &mc1.x, mc2.x, 0);
    if (bl & 2) clipmacro(&mc1.y, mc2.y, &mc1.x, mc2.x, 319);
    if (bh & 1) clipmacro(&mc2.y, mc1.y, &mc2.x, mc1.x, 0);
    if (bh & 2) clipmacro(&mc2.y, mc1.y, &mc2.x, mc1.x, 319);
    return 0;
}
static int clipliney(void)
{
    int bl = 0, bh = 0;
    if (mc1.y < 0) bl |= 4;
    if (mc1.y > 199) bl |= 8;
    if (mc2.y < 0) bh |= 4;
    if (mc2.y > 199) bh |= 8;
    if (bl & bh) return 1;
    if (bl & 4) clipmacro(&mc1.x, mc2.x, &mc1.y, mc2.y, 0);
    if (bl & 8) clipmacro(&mc1.x, mc2.x, &mc1.y, mc2.y, 199);
    if (bh & 4) clipmacro(&mc2.x, mc1.x, &mc2.y, mc1.y, 0);
    if (bh & 8) clipmacro(&mc2.x, mc1.x, &mc2.y, mc1.y, 199);
    return 0;
}
static uint32_t dw(P p) { return (uint32_t)(uint16_t)p.y << 16 | (uint16_t)p.x; }
static void clipanypoly(int n)          /* cap3 (n = 4) */
{
    uint32_t edx = 0x80008000u;
    int bx = 0;
    for (int i = 0; i < n; i++) {
        mc1 = mpolyi[(i + n - 1) % n];
        mc2 = mpolyi[i];
        if (clipliney()) continue;
        if (dw(mc1) != edx) { mclip2[bx++] = mc1; edx = dw(mc1); }
        if (dw(mc2) != edx) { mclip2[bx++] = mc2; edx = dw(mc2); }
    }
    int cx = bx;
    if (dw(mclip2[0]) == edx) cx--;
    mpolysides = cx;
    if (cx <= 2) {
        if (cx == 0) return;
        mc1 = mclip2[0]; mc2 = mclip2[1];
        if (clipliney() || cliplinex()) { mpolysides = 0; return; }
        mpoly[0] = mc1; mpoly[1] = mc2;
        mpolysides = dw(mc1) == dw(mc2) ? 1 : 2;
        return;
    }
    edx = 0x80008000u;
    bx = 0;
    for (int i = 0; i < cx; i++) {
        mc1 = mclip2[(i + cx - 1) % cx];
        mc2 = mclip2[i];
        if (cliplinex()) continue;
        if (dw(mc1) != edx) { mpoly[bx++] = mc1; edx = dw(mc1); }
        if (dw(mc2) != edx) { mpoly[bx++] = mc2; edx = dw(mc2); }
    }
    int m = bx;
    if (dw(mpoly[0]) == edx) m--;
    mpolysides = m;
}

/* drawline into vbuf (40-byte rows), clipleft 0 */
static u8 vbuf[8000];
static void drawline(int16_t ax, int16_t bx, int16_t dx, int16_t cx)
{
    if (bx == cx) return;
    if (bx > cx) { int16_t t = bx; bx = cx; cx = t; t = ax; ax = dx; dx = t; }
    int dy = cx - bx;
    int si = bx * 40 + ((uint16_t)ax >> 3), bit = ax & 7, dir;
    int16_t xc, b;
    if (ax < dx) { dir = 1; xc = (int16_t)(dx - ax); }
    else { dir = -1; xc = (int16_t)(ax - dx); }
    b = (int16_t)-(int16_t)((uint16_t)dy >> 1);
    int n = dy;
    for (;;) {
        vbuf[si] ^= (u8)(0x80 >> bit);
        si += 40;
        if (--n == 0) break;
        b = (int16_t)(b + xc);
        while (b >= 0) {
            bit += dir;
            if (bit < 0) { bit = 7; si--; }
            if (bit > 7) { bit = 0; si++; }
            b = (int16_t)(b - dy);
        }
    }
}
static void asmbox(int16_t x1, int16_t y1, int16_t x2, int16_t y2, int16_t x3, int16_t y3, int16_t x4, int16_t y4)
{
    mpolyi[0] = (P){ x1, y1 }; mpolyi[1] = (P){ x2, y2 };
    mpolyi[2] = (P){ x3, y3 }; mpolyi[3] = (P){ x4, y4 };
    clipanypoly(4);
    int n = mpolysides;
    if (n == 0) return;
    for (int i = 0; i + 1 < n; i++)
        drawline(mpoly[i].x, mpoly[i].y, mpoly[i + 1].x, mpoly[i + 1].y);
    drawline(mpoly[n - 1].x, mpoly[n - 1].y, mpoly[0].x, mpoly[0].y);
}
/* blit16 / blit16b: rows XOR-filled from the left into vram (rows of rb) */
static void blit(u32 vram, int rb)
{
    for (int y = 0; y < 200; y++) {
        int st = 0;
        for (int j = 0; j < 40; j++) {
            u8 s = vbuf[y * 40 + j], o = 0;
            for (int i = 7; i >= 0; i--) {
                st ^= s >> i & 1;
                o |= (u8)(st << i);
            }
            vw(vram + (u32)y * (u32)rb + (u32)j, o);
        }
    }
}

#define I16(v) ((int16_t)(v))
static int16_t rot, rota, rot2, vm, vma, plv, pl;
static u32 vram;
static void bars(int n, int16_t wx, int16_t wy)
{
    int16_t hx, hy, vx, vy;
    memset(vbuf, 0, 8000);
    hx = I16(I16(I16(msin[(rot + 0) & 1023] * 16) * 6) / 5);
    hy = I16(msin[(rot + 256) & 1023] * 16);
    vx = I16(I16(msin[(rot + 256) & 1023] * 6) / 5);
    vy = msin[(rot + 512) & 1023];
    if (n == 1) { vx = I16(I16(vx * vm) / 100); vy = I16(I16(vy * vm) / 100); }
    else { vx = I16(I16(vx * I16(vm / 64)) / 100); vy = I16(I16(vy * I16(vm / 64)) / 100); }
    for (int16_t c = -10; c < 11; c += 2) {
        int16_t cx = I16(I16(vx * c) * 2), cy = I16(I16(vy * c) * 2);
        int16_t x1 = I16(I16(I16(I16(-hx) - vx) + cx) / 16 + wx), y1 = I16(I16(I16(I16(-hy) - vy) + cy) / 16 + wy);
        int16_t x2 = I16(I16(I16(I16(-hx) + vx) + cx) / 16 + wx), y2 = I16(I16(I16(I16(-hy) + vy) + cy) / 16 + wy);
        int16_t x3 = I16(I16(I16(hx + vx) + cx) / 16 + wx), y3 = I16(I16(I16(hy + vy) + cy) / 16 + wy);
        int16_t x4 = I16(I16(I16(hx - vx) + cx) / 16 + wx), y4 = I16(I16(I16(hy - vy) + cy) / 16 + wy);
        asmbox(x1, y1, x2, y2, x3, y3, x4, y4);
    }
    if (n == 1) {
        rot = I16(rot + 2); vm = I16(vm + vma);
        if (vm < 25) { vm = I16(vm - vma); vma = I16(-vma); }
        vma--;
    } else {
        rot = I16(rot + rota / 10); vm = I16(vm + vma);
        if (vm < 0) { vm = I16(vm - vma); vma = I16(-vma); }
        vma--; rota++;
    }
}
static void doit12(int n, int count)
{
    rot = n == 1 ? 45 : 50; rota = 10;
    vm = n == 1 ? 50 : 100 * 64; vma = 0;
    mwaitborder();
    plv = 0; pl = 1;
    while (count > 0) {
        count -= mwaitborder();
        bars(n, 160, 100);
        mapmask = pl;
        blit(vram, 40);
        crtc_start = (u16)((crtc_start & 0xFF) | (plv * 0x20) << 8);
        plv = (plv + 1) & 7;
        vram = (u32)plv * 0x2000;
        if (!plv) { pl <<= 1; if (pl > 15) pl = 1; }
    }
}
static void doit3(int count)
{
    int16_t xpos = 320, xposa = 0, repeat = 1, wx = 0, wy = 0;
    rot = 45; rota = 10; rot2 = 0;
    vm = 100 * 64; vma = 0;
    mwaitborder();
    memset(dac, 0, 48);
    mapmask = 15;
    for (u32 a = 0; a < 65536; a++) vw(a, 0);
    crtc_start = 40; rowbytes = 80;     /* 0Dh 40, 0Ch 0, 13h 40 */
    vram = 40;
    plv = 0; pl = 1;
    while (count > 0) {
        s32 a = getmframe();
        if (a > 2520) {
            if (xpos != 0) xpos = 0;
            else break;
        }
        if (count < 333) {
            while (repeat--) {
                xpos = I16(xpos - xposa / 4);
                if (xpos < 0) xpos = 0;
                else xposa++;
            }
            if (xpos == 0) break;
        }
        if (rot2 < 32) {
            wx = I16(I16(msin[(rot2 + 0) & 1023] * rot2) / 8 + 160);
            wy = I16(I16(msin[(rot2 + 256) & 1023] * rot2) / 8 + 100);
        } else {
            wx = I16(msin[(rot2 + 0) & 1023] / 4 + 160);
            wy = I16(msin[(rot2 + 256) & 1023] / 4 + 100);
        }
        rot2 += 17;
        crtc_start = (u16)((crtc_start & 0xFF00) | (u8)(xpos / 8));
        count -= (repeat = (int16_t)mwaitborder());
        pelr = xpos & 7;
        bars(3, wx, wy);
        mapmask = pl;
        blit(vram, 80);
        crtc_start = (u16)((crtc_start & 0xFF) | (plv * 0x20) << 8);
        plv = (plv + 2) & 7;
        vram = (u32)plv * 0x2000 + 40;
        if (!plv) { pl <<= 1; if (pl > 15) pl = 1; }
    }
}

static void model_troll(void)
{
    const u8 *t = rom + (be32(rom + 0x40000 + 8 + 48 * 12) & 0xFFFFFF);   /* unswapped */
    u8 palette[768], palfade[16 * 768];
    memcpy(palette, t, 768);
    /* mode 13h, inittwk */
    unchained = 1; overscan = 0; crtc_start = 0; pelr = 0;
    memset(dac, 0, 768);
    memset(tpage, 0, sizeof tpage);
    waitb();
    waitb();
    waitb();
    for (int y = 0; y < 200; y++)
        for (int x = 0; x < 320; x++)
            tpage[y * 640 + 320 + x] = t[768 + y * 320 + x];
    for (int y = 0; y < 16; y++)
        for (int a = 0; a < 768; a++) {
            int c = palette[a] + 45 - y * 3;
            palfade[y * 768 + a] = (u8)(c > 63 ? 63 : c);
        }
    waitb();
    setpal(0, palette, 512);
    BUSY(({ int p = (int)demo_mus_pos(), o = p >> 8, r = p & 255; o > 35 || (o == 35 && r > 48); }));
    stage = "slide"; stage_no = 8;
    int16_t count = 300, xposa = 0, xpos = 0;
    while (count > 0) {
        if (xpos == 320) break;
        xpos += xposa / 4;
        if (xpos > 320) xpos = 320;
        else xposa++;
        crtc_start = (u16)((crtc_start & 0xFF00) | (u8)(xpos / 4));
        waitb(); count--;
        pelr = (xpos & 3) * 2;
    }
    stage = "ripple"; stage_no = 9;
    int16_t c = 0, ripple = 0, ripplep = 8;
    count = 50;
    while (count > 0) {
        if (ripplep > 1023) ripplep = 1024;
        else ripplep = I16(ripplep * 5 / 4);
        xpos = I16(320 + msin[ripple & 1023] / ripplep);
        ripple = I16(ripple + ripplep + 100);
        crtc_start = (u16)((crtc_start & 0xFF00) | (u8)(xpos / 4));
        waitb(); count--;
        pelr = (xpos & 3) * 2;
        if (c < 16) { setpal(0, palfade + c * 768, 512); c++; }
    }
    setpal(0, palette, 512);
    stage = "hold"; stage_no = 10;
    count = 420; xpos = 320;
    while (count > 0) {
        int a = demo_musplus();
        if (a > -6 && a < 16) break;
        crtc_start = (u16)((crtc_start & 0xFF00) | (u8)(xpos / 4));
        waitb(); count--;
        pelr = (xpos & 3) * 2;
    }
}

static void model(void)
{
    for (int c = 0; c < 16; c++)        /* KOE.C:119-168 (char arithmetic) */
        for (int a = 0; a < 16; a++) {
            int x = (a & 1) + (a >> 1 & 1) + (a >> 2 & 1) + (a >> 3 & 1);
            static const int lv[5][3] = { { 0, 0, 0 }, { 38 * 64 / 111, 33 * 64 / 111, 44 * 64 / 111 },
                { 52 * 64 / 111, 45 * 64 / 111, 58 * 64 / 111 }, { 67 * 64 / 111, 61 * 64 / 111, 73 * 64 / 111 },
                { 83 * 64 / 111, 77 * 64 / 111, 89 * 64 / 111 } };
            signed char *p = (signed char *)&kpal[c * 48 + a * 3];
            p[0] = (signed char)lv[x][0]; p[1] = (signed char)lv[x][1]; p[2] = (signed char)lv[x][2];
            p[0] = (signed char)(p[0] * (10 + c * 9 / 9) / 10); if (p[0] > 63) p[0] = 63;
            p[1] = (signed char)(p[1] * (10 + c * 7 / 9) / 10); if (p[1] > 63) p[1] = 63;
            p[2] = (signed char)(p[2] * (10 + c * 5 / 9) / 10); if (p[2] > 63) p[2] = 63;
        }
    for (int b = 0; b < 16; b++)
        for (int c = 0; c < 256; c++) {
            int a = c > 127 ? c - 256 : c;
            power0[b][c] = (int8_t)(b == 15 ? c : a * b / 15);
        }
    stage = "wait"; stage_no = 0;
    BUSY(demo_musplus() >= -4);
    mt0 = tick(clk);
    stage = "koeb"; stage_no = 1;
    koeb();
    stage = "koea"; stage_no = 2;
    koea();
    stage = "flash"; stage_no = 3;
    flash(-1); flash(32); flash(64); flash(192); flash(256);
    rowbytes = 40; crtc_start = 0; pelr = 0; mapmask = 15;
    for (u32 a = 0; a < 64000; a++) vw(a, 0);
    for (u32 a = 0; a < 8000; a++) vw(a, 255);
    for (int a = 0; a < 16; a++) { flpal1[a * 3] = a * 6 / 2; flpal1[a * 3 + 1] = a * 7 / 2; flpal1[a * 3 + 2] = a * 8 / 2; }
    BUSY(demo_musplus() >= -3);
    BUSY((musrow() & 7) == 7);
    stage = "wipe"; stage_no = 4;
    for (int b = 0; b < 4; b++) {
        int zly, zy = 0, zya = 0;
        for (int a = 256; a > -400; a -= 32) {
            zly = zy; zya++; zy += zya;
            for (int y = zly; y < zy; y++)
                for (int i = 0; i < 10; i++) vw((u32)(y * 40 + b * 10 + i), 0);
            flash(a >= 0 ? a : 0);
        }
        BUSY((musrow() & 7) == 7);
        flash(-1); flash(32); flash(64); flash(192); flash(256);
    }
    vram = 0;
    stage = "doit1"; stage_no = 5;
    doit12(1, 70 * 6);
    stage = "doit2"; stage_no = 6;
    doit12(2, 70 * 12);
    stage = "doit3"; stage_no = 7;
    doit3(70 * 14);
    stage = "troll"; stage_no = 8;
    model_troll();
    model_end = 1;
    record();
}

static void pc(void) { printf("C hits %ld misses %ld", chits, cmiss); puts(""); }
int main(int argc, char **argv)
{
    if (argc < 2) return 1;
    atexit(pc);
    for (int i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "split")) split_rand = 1;
        if (!strcmp(argv[i], "tick1")) tick_one = 1;
        if (!strncmp(argv[i], "v=", 2)) techno_vars = atoi(argv[i] + 2);
    }
    FILE *f = fopen(argv[1], "rb");
    rom = malloc(4 << 20); fread(rom, 1, 4 << 20, f); fclose(f);
    f = fopen("sin.bin", "rb"); fread(msin, 2, 1024, f); fclose(f);
    f = fopen("circle.bin", "rb"); fread(circ, 1, 24000, f); fclose(f);
    f = fopen("circle2.bin", "rb"); fread(circ2, 1, 8000, f); fclose(f);
    if (mmap((void *)0x24000000, 131072, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) == MAP_FAILED) return 2;
    u32 sz[4];
    for (int i = 0; i < 4; i++) demo_data(45 + i, &sz[i]);
    printf("data sizes %u %u %u %u\n", sz[0], sz[1], sz[2], sz[3]);
    {   /* the port's sin = SIN1024.INC */
        const u8 *s = demo_data(47, 0);
        for (int i = 0; i < 1024; i++)
            if ((int16_t)(s[2 * i] << 8 | s[2 * i + 1]) != msin[i]) { printf("sin differs at %d\n", i); return 3; }
    }
    techno_init();
    model();
    static const char *names[] = { "wait", "koeb", "koea", "flash", "wipe", "doit1", "doit2", "doit3", "slide", "ripple", "hold" };
    printf("frames %ld (clock %d), frames differing %ld (first at %ld), pixels %ld, border %ld, port done %d\n",
           frames, clk, bad_frames, first_bad, bad_px, bad_border, phase == T_DONE);
    for (int i = 0; i < 11; i++)
        if (stage_bad[i]) printf("  %s: %ld frames\n", names[i], stage_bad[i]);
    return 0;
}
