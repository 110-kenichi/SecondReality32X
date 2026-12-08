/* Model of the original GLENZ main loop, written from the 8086 sources
 * (reference/SecondReality/GLENZ MAIN.C, VEC.ASM, MATH.ASM, NEW.ASM),
 * register by register. Host only: the reference for sh/part_glenz.c. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef int16_t s16; typedef uint16_t u16; typedef int32_t s32;
typedef uint32_t u32; typedef uint8_t u8; typedef int64_t s64;

static s16 o_sinc[4500];          /* MATHSIN.INC sintable16 + costable16 */
static s16 o_sin1024[1024];       /* GLENZ/SIN1024.INC */
static u8 o_fc[64784];            /* FC.UH */

static void o_load_words(const char *fn, s16 *dst, int n)
{
    FILE *f = fopen(fn, "r"); char line[4096]; int k = 0;
    if (!f) { perror(fn); exit(1); }
    while (fgets(line, sizeof line, f)) {
        char *s = line; while (*s == ' ' || *s == '\t') s++;
        char *c = strchr(s, ';'); if (c) *c = 0;
        if ((s[0] == 'd' || s[0] == 'D') && (s[1] == 'w' || s[1] == 'W') && (s[2] == ' ' || s[2] == '\t')) {
            s += 2;
            for (;;) {
                while (*s == ' ' || *s == '\t' || *s == ',') s++;
                if (!*s || *s == '\n' || *s == '\r') break;
                if (k >= n) break;
                dst[k++] = (s16)strtol(s, &s, 10);
            }
        }
    }
    fclose(f);
    if (k != n) { fprintf(stderr, "%s: %d words\n", fn, k); exit(1); }
}

#ifndef REF                 /* run.sh: -DREF=\"$REF/GLENZ/\" */
#define REF "/mnt/d/OpenCode/SecondReality-A1200/reference/SecondReality/GLENZ/"
#endif
static void o_load(void)
{
    o_load_words(REF "MATHSIN.INC", o_sinc, 4500);
    o_load_words(REF "SIN1024.INC", o_sin1024, 1024);
    FILE *f = fopen(REF "FC.UH", "rb");
    if (!f || fread(o_fc, 1, 64784, f) != 64784) { perror("FC.UH"); exit(1); }
    fclose(f);
}

/* ---- MAIN.C data ---- */
#define ZZZ 50
#define QQQ 99
static const s32 o_points[43] = {14,
-100*ZZZ,-100*ZZZ,-100*ZZZ, 100*ZZZ,-100*ZZZ,-100*ZZZ, 100*ZZZ,100*ZZZ,-100*ZZZ,
-100*ZZZ,100*ZZZ,-100*ZZZ, -100*ZZZ,-100*ZZZ,100*ZZZ, 100*ZZZ,-100*ZZZ,100*ZZZ,
100*ZZZ,100*ZZZ,100*ZZZ, -100*ZZZ,100*ZZZ,100*ZZZ, 0*ZZZ,0*ZZZ,-170*ZZZ,
0*ZZZ,0*ZZZ,170*ZZZ, 170*ZZZ,0*ZZZ,0*ZZZ, -170*ZZZ,0*ZZZ,0*ZZZ,
0*ZZZ,170*ZZZ,0*ZZZ, 0*ZZZ,-170*ZZZ,0*ZZZ};
static const s32 o_pointsb[43] = {14,
-60*QQQ,-60*QQQ,-60*QQQ, 60*QQQ,-60*QQQ,-60*QQQ, 60*QQQ,60*QQQ,-60*QQQ,
-60*QQQ,60*QQQ,-60*QQQ, -60*QQQ,-60*QQQ,60*QQQ, 60*QQQ,-60*QQQ,60*QQQ,
60*QQQ,60*QQQ,60*QQQ, -60*QQQ,60*QQQ,60*QQQ, 0,0,-105*QQQ, 0,0,105*QQQ,
105*QQQ,0,0, -105*QQQ,0,0, 0,105*QQQ,0, 0,-105*QQQ,0};
static const u16 o_epolys[] = {
3,0x4002,0,1,8, 3,0x4004,1,2,8, 3,0x4006,2,3,8, 3,0x4008,3,0,8,
3,0x400a,2,1,10, 3,0x400c,1,5,10, 3,0x400e,5,6,10, 3,0x4010,6,2,10,
3,0x4012,2,6,12, 3,0x4014,6,7,12, 3,0x4016,7,3,12, 3,0x4018,3,2,12,
3,0x401a,0,3,11, 3,0x401c,3,7,11, 3,0x401e,7,4,11, 3,0x4020,4,0,11,
3,0x4022,5,1,13, 3,0x4024,1,0,13, 3,0x4026,0,4,13, 3,0x4028,4,5,13,
3,0x402a,5,4,9, 3,0x402c,4,7,9, 3,0x402e,7,6,9, 3,0x4030,6,5,9, 0};
static const u16 o_epolysb[] = {
3,0x4004,0,1,8, 3,0x4002,1,2,8, 3,0x4004,2,3,8, 3,0x4002,3,0,8,
3,0x4004,2,1,10, 3,0x4002,1,5,10, 3,0x4004,5,6,10, 3,0x4002,6,2,10,
3,0x4004,2,6,12, 3,0x4002,6,7,12, 3,0x4004,7,3,12, 3,0x4002,3,2,12,
3,0x4004,0,3,11, 3,0x4002,3,7,11, 3,0x4004,7,4,11, 3,0x4002,4,0,11,
3,0x4004,5,1,13, 3,0x4002,1,0,13, 3,0x4004,0,4,13, 3,0x4002,4,5,13,
3,0x4004,5,4,9, 3,0x4002,4,7,9, 3,0x4004,7,6,9, 3,0x4002,6,5,9, 0};

/* ---- state ---- */
static u8 o_vram[65536], o_bgpic[65536], o_dac[768], o_pal[48], o_backpal[48];
static u8 o_lightshift;
static u8 o_rolcol[256], o_rolused[256];
static int o_frame;
static int o_rx, o_ry, o_rz, o_ypos, o_yposa, o_boingm = 6, o_boingd = 7;
static int o_jello, o_jelloa;
static int o_xscale = 120, o_yscale = 120, o_zscale = 120, o_bscale;
static int o_oxp, o_oyp, o_ozp, o_oxb, o_oyb, o_ozb;
static const int o_zpos = 7500;

/* statistics */
static int st_y1_over, st_slot32, st_maxvis, st_maxev, st_maxnl, st_maxedges, st_dupgarbage;

/* ---- MATH.ASM ---- */
static s16 o_m16(s16 a, s16 b) { return (s16)(((s32)a * b) >> 15); }
static int o_checkdeg(int r)
{
    for (;;) {
        u16 u = (u16)r;
        if (u < 3600) return u;
        if ((s16)u < 0) r = (s16)u + 3600; else r = (s16)u - 3600;
    }
}
/* _cmatrix_yxz(rotx, roty, rotz, m): MATH.ASM:31-44 stores roty in [0],
 * rotx in [2]; calcmatrix reads "ROT-X" from [0] */
static void o_cmatrix_yxz(int rotx, int roty, int rotz, s16 *m)
{
    int ax_ = o_checkdeg(roty), ay_ = o_checkdeg(rotx), az_ = o_checkdeg(rotz);
    s16 xs = o_sinc[ax_], xc = o_sinc[ax_ + 900];
    s16 ys = o_sinc[ay_], yc = o_sinc[ay_ + 900];
    s16 zs = o_sinc[az_], zc = o_sinc[az_ + 900];
    s16 d0, d2, d12, d14, cx, t;
    d14 = o_m16(ys, zs);
    d0 = o_m16(yc, zc);
    d14 = (s16)(d14 - o_m16(d0, xs));
    cx = o_m16(xs, ys);
    d0 = (s16)(d0 - o_m16(zs, cx));
    d2 = o_m16(zc, cx);
    t = o_m16(yc, zs);
    d2 = (s16)(d2 + t);
    d12 = o_m16(xs, t);
    d12 = (s16)(d12 + o_m16(ys, zc));
    m[0] = d0; m[1] = d2; m[2] = (s16)-o_m16(xc, ys);
    m[3] = (s16)-o_m16(xc, zs); m[4] = o_m16(xc, zc); m[5] = xs;
    m[6] = d12; m[7] = d14; m[8] = o_m16(xc, yc);
}

/* ---- VEC.ASM ---- */
static s32 o_mt[9], o_xadd, o_yadd, o_zadd;
static void o_setmatrix(const s16 *m, s32 x, s32 y, s32 z)
{
    for (int i = 0; i < 9; i++) o_mt[i] = m[i];
    o_xadd = x; o_yadd = y; o_zadd = z;
}
/* lists: [0] count, then x,y,z */
static void o_rotlist(s32 *dst, const s32 *src)
{
    int n = (u16)src[0], have = (u16)dst[0];
    dst[0] = (dst[0] & ~0xFFFF) | (u16)(have + n);
    s32 *o = dst + 1 + have * 3; const s32 *i = src + 1;
    for (int k = 0; k < n; k++, i += 3, o += 3) {
        s64 r0 = (s64)o_mt[0] * i[0] + (s64)o_mt[1] * i[1] + (s64)o_mt[2] * i[2];
        s64 r1 = (s64)o_mt[3] * i[0] + (s64)o_mt[4] * i[1] + (s64)o_mt[5] * i[2];
        s64 r2 = (s64)o_mt[6] * i[0] + (s64)o_mt[7] * i[1] + (s64)o_mt[8] * i[2];
        o[0] = (s32)(r0 >> 15) + o_xadd;
        o[1] = (s32)(r2 >> 15) + o_yadd;
        o[2] = (s32)(r1 >> 15) + o_zadd;
    }
}
static void o_cliplist(s32 *l)
{
    int n = (u16)l[0];
    for (int k = 0; k < n; k++) if (l[1 + k * 3 + 1] >= 1500) l[1 + k * 3 + 1] = 1500;
}
/* projected: 6 words a point: x, y, flags, -, z(lo), z(hi) */
static s16 o_p3[1 + 256 * 6 + 2];
static void o_projlist(s16 *dst, const s32 *src)
{
    int n = (u16)src[0], have = (u16)dst[0];
    dst[0] = (s16)(have + n);
    s16 *o = dst + 2 + have * 6; const s32 *i = src + 1;
    for (int k = 0; k < n; k++, i += 3, o += 6) {
        s32 z = i[2], zz = z; u16 bp = 0;
        o[4] = (s16)z; o[5] = (s16)(z >> 16);
        if (zz < 128) { zz = 128; bp |= 16; }
        s16 y = (s16)((s32)((s64)i[1] * 213 / zz) + 130);
        if (y > 199) bp |= 8;
        if (y < 0) bp |= 4;
        o[1] = y;
        s16 x = (s16)((s32)((s64)i[0] * 256 / zz) + 160);
        if (x > 319) bp |= 2;
        if (x < 0) bp |= 1;
        o[0] = x;
        o[2] = (s16)bp;
    }
}

static s16 o_polylist[512];
static u16 o_bp;                /* ceasypolylist's BP, kept across faces */
static int o_glz2;              /* demomode[0] = demo_glz2 */
static int o_nvis;

static void o_demo_glz(int hidden, s32 n, s16 *cw)
{
    u16 w = (u16)*cw;
    if (hidden) {
        u8 id = w & 255, al = o_rolcol[id];
        o_rolcol[id] = 0; o_rolused[al] = 0;
        al = (u8)(((id >> 1) & 1) << 2);
        *cw = (s16)((w & 0xFF00) | al);
        return;
    }
    o_nvis++;
    u8 cl; s16 ax;
    if (o_lightshift != 9) {
        cl = o_lightshift;
        u16 t1 = (u16)((u32)n >> 8);
        u16 t2 = (u16)((t1 >> 1) | ((((u32)n >> 16) & 1) << 15));
        ax = (s16)(t1 + t2);
    } else {
        cl = 7;
        ax = (s16)((u32)n >> 7);
    }
    if (ax < 0) ax = 0;
    if (ax > 63) ax = 63;
    u8 ah = (u8)ax;
    u8 id = w & 255, al = o_rolcol[id];
    if (al == 0) {
        u16 bp = 2;
        for (int c = 15; c; c--) { if (!o_rolused[bp]) break; bp += 2; }
        if (bp == 32) st_slot32++;
        al = (u8)bp;
        o_rolcol[id] = al; o_rolused[bp] = 1;
    }
    o_bp = w;
    al = (u8)(al << 3);
    *cw = (s16)((w & 0xFF00) | al);
    u8 r, g, b;
    if (w & 2) { b = ah; ah >>= 1; g = ah; r = cl; }
    else { r = cl = ah; g = ah; b = ah; }
    (void)r;
    int idx = al;
    for (int z = 0; z < 16; z++, idx++) {
        u8 R = (u8)(cl + (o_backpal[z * 3] >> 2)), G = (u8)(g + (o_backpal[z * 3 + 1] >> 2)),
           B = (u8)(b + (o_backpal[z * 3 + 2] >> 2));
        idx &= 255;
        o_dac[idx * 3] = R < 64 ? R : 63; o_dac[idx * 3 + 1] = G < 64 ? G : 63;
        o_dac[idx * 3 + 2] = B < 64 ? B : 63;
    }
}

static void o_ceasypolylist(s16 *pl, const u16 *polys, const s16 *p3)
{
    const s16 *pts = p3 + 2;
    int di = 0; o_bp = 0xFFFF;
    for (;;) {
        u16 sides = *polys++;
        if (!sides) break;
        di++;                                   /* count word */
        pl[di++] = (s16)*polys++;               /* colour */
        int cnt = di;
        for (int c = sides; c; c--) {
            u16 ix = *polys++;
            if (ix == o_bp) continue;
            o_bp = ix;
            pl[di++] = pts[ix * 6]; pl[di++] = pts[ix * 6 + 1];
        }
        if (pl[cnt] == pl[di - 2] && pl[cnt + 1] == pl[di - 1]) di -= 2;
        pl[cnt - 2] = (s16)((di - cnt) / 2);
        /* checkhiddenbx */
        const s16 *v = pl + cnt;
        s32 a = (s32)(s16)(v[0] - v[2]) * (s16)(v[1] - v[5]);
        s32 b = (s32)(s16)(v[1] - v[3]) * (s16)(v[0] - v[4]);
        s32 n = (s32)((u32)a - (u32)b);
        int hidden = n < 0;
        if (o_glz2) {
            if (!hidden) { u16 w = (u16)pl[cnt - 1]; pl[cnt - 1] = (s16)((w & 0xFF00) | ((w >> 1) & 1)); }
        } else o_demo_glz(hidden, n, &pl[cnt - 1]);
    }
    pl[di] = 0;
}

/* ---- NEW.ASM ---- */
typedef struct { s32 x; s16 y1, y2; u16 color; int next; s32 dx; } o_edge;
static o_edge o_ne[512];
static int o_nec;               /* next free (1-based index; 0 = none) */
static int o_nep[256];
static u16 o_newdata[65536 / 2];  /* words */
static u16 o_ndp0, o_ndp;
static int o_nl[256];

static void o_ng_init(void)
{
    o_nec = 1;
    o_ndp0 ^= 0x8000; o_ndp = o_ndp0;
    memset(o_nep, 0, sizeof o_nep);
    if (o_newdata[0] == 0) o_newdata[0] = 0xFFFF;
    if (o_newdata[0x4000] == 0) o_newdata[0x4000] = 0xFFFF;
}

static void o_newgroup1(const s16 *pg)
{
    int bp = o_nec;
    for (;;) {
        int sides = (u16)pg[0];
        if (!sides) break;
        u16 color = (u16)pg[1];
        const s16 *v = pg + 2;
        for (int k = 0; k < sides; k++) {
            const s16 *s = v + k * 2, *d = k == sides - 1 ? v : v + k * 2 + 2;
            o_edge *e = &o_ne[bp];
            e->color = color;
            s16 y1 = s[1], y2 = d[1], x1, x2;
            if (y1 > y2) { s16 t = y1; y1 = y2; y2 = t; x1 = d[0]; x2 = s[0]; }
            else { x1 = s[0]; x2 = d[0]; }
            e->y1 = y1; e->y2 = y2; e->x = (s32)((u32)(u16)x1 << 16);
            u16 dy = (u16)(y2 - y1);
            if (dy == 0) continue;
            s32 num = (s32)((u32)(u16)(x2 - x1) << 16);
            e->dx = num / (s32)dy;
            if (y1 < 0) {
                if (e->y2 <= 0) continue;
                u32 ny = (u16)(-y1);
                e->x += (s32)((u32)e->dx * ny);
                y1 = 0; e->y1 = 0;
            }
            if ((u16)y1 >= 256) { st_y1_over++; continue; }   /* model: logged */
            int h = o_nep[y1];
            if (!h) { o_nep[y1] = bp; e->next = 0; bp++; continue; }
            int dup = 0;
            for (int si = h; si; si = o_ne[si].next)
                if (o_ne[si].y2 == e->y2 && o_ne[si].x == e->x && o_ne[si].dx == e->dx) {
                    o_ne[si].color ^= (u8)e->color; dup = 1; break;
                }
            if (dup) continue;
            o_nep[y1] = bp; e->next = h; bp++;
        }
        pg = v + sides * 2;
    }
    o_nec = bp;
    if (bp > st_maxedges) st_maxedges = bp;
}

static void o_pass2(void)
{
    int nlc = 0;
    u16 ndp = o_ndp;
    for (int yrow = 0; yrow < 200; yrow++) {
        for (int b = o_nep[yrow]; b; b = o_ne[b].next) o_nl[nlc++] = b;
        if (nlc > st_maxnl) st_maxnl = nlc;
        for (int k = 1; k < nlc; k++) {
            int i = o_nl[k]; s32 x = o_ne[i].x; int j = k - 1;
            while (j >= 0 && x < o_ne[o_nl[j]].x) { o_nl[j + 1] = o_nl[j]; j--; }
            o_nl[j + 1] = i;
        }
        u16 cx = 0x8000; int w = 0;
        for (int s = 0; s < nlc; s++) {
            int b = o_nl[s];
            if (yrow >= o_ne[b].y2) continue;
            o_nl[w++] = b;
            s32 x = o_ne[b].x;
            o_ne[b].x = x + o_ne[b].dx;
            s16 ax = (s16)((u32)x >> 16);
            if (ax > 319) ax = 319;
            if (ax < 1) ax = 1;
            if (cx == (u16)ax) { o_newdata[(u16)(ndp - 2) / 2] ^= o_ne[b].color; continue; }
            o_newdata[ndp / 2] = (u16)(ax + yrow * 320);
            o_newdata[(u16)(ndp + 2) / 2] = o_ne[b].color;
            ndp += 4;
            cx = o_ne[b].color;
        }
        nlc = w;
    }
    o_newdata[ndp / 2] = 63999; o_newdata[(u16)(ndp + 2) / 2] = 0; ndp += 4;
    o_newdata[ndp / 2] = 0xFFFF; o_newdata[(u16)(ndp + 2) / 2] = 0; ndp += 4;
    int ev = (u16)(ndp - o_ndp0) / 4;
    if (ev > st_maxev) st_maxev = ev;
    o_ndp = ndp;
}

static void o_pass3(void)
{
    u16 si = o_ndp0, bx = si ^ 0x8000, di = 0;
    u8 al = 0, ah = 0;
    u16 dxp = o_newdata[bx / 2], dxc = o_newdata[bx / 2 + 1]; bx += 4;
    u16 cxp = o_newdata[si / 2], cxc = o_newdata[si / 2 + 1]; si += 4;
    for (;;) {
        if (dxp < cxp || (dxp == cxp && cxp != 0xFFFF)) {
            if (al != ah) for (u16 c = (u16)(dxp - di); c; c--, di++) o_vram[di] = al | o_bgpic[di];
            di = dxp; ah ^= (u8)dxc;
            dxp = o_newdata[bx / 2]; dxc = o_newdata[bx / 2 + 1]; bx += 4;
        } else if (dxp == cxp) {
            break;
        } else {
            if (al != ah) for (u16 c = (u16)(cxp - di); c; c--, di++) o_vram[di] = al | o_bgpic[di];
            di = cxp; al ^= (u8)cxc;
            cxp = o_newdata[si / 2]; cxc = o_newdata[si / 2 + 1]; si += 4;
        }
    }
}

/* ---- MAIN.C ---- */
static u8 o_bounce_vram_init_done;
static void o_bounce(void)         /* MAIN.C:316-352, the picture left in vram */
{
    int yy = 0, ya = 0, y, y1, y2, b = 0, c, ry;
    memset(o_vram, 0, sizeof o_vram);
    for (;;) {
        ya++; yy += ya;
        if (yy > 48 * 16) { yy -= ya; ya = -ya * 2 / 3; if (ya > -4 && ya < 4) break; }
        y = yy / 16; y1 = 130 + y / 2; y2 = 130 + y * 3 / 2;
        if (y2 != y1) b = 25600 / (y2 - y1);
        u8 *pd = o_vram + (y1 - 4) * 320;
        for (ry = y1 - 4; ry < y1; ry++, pd += 320) { if (ry > 199) continue; memset(pd, 0, 320); }
        for (c = 0, ry = y1; ry < y2; ry++, pd += 320, c += b) {
            if (ry > 199) continue;
            memcpy(pd, o_fc + 784 + (c / 256) * 320, 320);
        }
        for (c = 0; c < 16; c++, pd += 320, ry++) {
            if (ry > 199) continue;
            if (c > 7) memset(pd, 0, 320); else memcpy(pd, o_fc + 784 + (100 + c) * 320, 320);
        }
    }
}

static void o_start(void)      /* MAIN.C:354-404 after the bounce */
{
    for (int a = 0; a < 48; a++) o_backpal[a] = o_fc[16 + a];
    for (int a = 0; a < 256; a++) {
        int b = a < 16 ? a : a & 7, r = o_backpal[b * 3], g = o_backpal[b * 3 + 1];
        b = o_backpal[b * 3 + 2];
        if ((a & 8) && a > 15) { r += 16; g += 16; b += 16; }
        o_dac[a * 3] = r > 63 ? 63 : r; o_dac[a * 3 + 1] = g > 63 ? 63 : g;
        o_dac[a * 3 + 2] = b > 63 ? 63 : b;
    }
    o_lightshift = 9;
    o_ypos = -9000; o_yposa = 0;
    memcpy(o_bgpic, o_vram, 64000);
    memcpy(o_pal, o_dac, 48);
}

static void o_step(void)       /* MAIN.C:418-583, one 70 Hz frame */
{
    int a, b, y, r, g;
    o_frame++;
    o_rx += 32; o_ry += 7;
    o_rx %= 3 * 3600; o_ry %= 3 * 3600; o_rz %= 3 * 3600;
    if (o_frame > 900) {
        a = o_frame - 900;
        b = o_frame - 900; if (b > 50) b = 50;
        o_oxp = o_sin1024[(a * 3) & 1023] * b / 10;
        o_oyp = o_sin1024[(a * 5) & 1023] * b / 10;
        o_ozp = (o_sin1024[(a * 4) & 1023] / 2 + 128) * b / 16;
        if (o_frame > 1800) {
            a = o_frame - 1800 + 64; if (a > 1024) a = 1024;
            o_oxb = (s32)(-o_sin1024[(a * 6) & 1023]) * (s32)a / 40;
            o_oyb = (s32)(-o_sin1024[(a * 7) & 1023]) * (s32)a / 40;
            o_ozb = (s32)(o_sin1024[(a * 8) & 1023] + 128) * (s32)a / 40;
        } else {
            o_oxb = -o_sin1024[(a * 6) & 1023];
            o_oyb = -o_sin1024[(a * 7) & 1023];
            o_ozb = o_sin1024[(a * 8) & 1023] + 128;
        }
        b = 1800 - o_frame;
        if (b < 0) { if (b < -99) b = -99; o_oyp -= b * b / 2; }
    }
    if (o_frame > 800) {
        if (o_frame > 1220 + 789) {
            if (o_xscale > 0) o_xscale--; if (o_yscale > 0) o_yscale--;
            if (o_zscale > 0) o_zscale--; if (o_bscale > 0) o_bscale--;
        } else if (o_frame > 1400 + 789) {
            if (o_bscale > 0) o_bscale -= 8; if (o_bscale < 0) o_bscale = 0;
        } else {
            if (o_bscale < 180) o_bscale += 2; else o_bscale = 180;
        }
        if (o_bscale > o_xscale) o_lightshift = 10;
    } else {
        if (o_frame < 640 + 70) {
            o_yposa += 31;
            o_ypos += o_yposa / 40;
            if (o_ypos > -300) {
                o_ypos -= o_yposa / 40;
                o_yposa = (s16)(-o_yposa * o_boingm) / o_boingd;   /* MS C int: 16 bits */
                o_boingm += 2; o_boingd++;
            }
            if (o_ypos > -900 && o_yposa > 0) { o_jello = (s16)((o_ypos + 900) * 5) / 3; o_jelloa = 0; }
        } else {
            if (o_ypos > -2800) o_ypos -= 16; else if (o_ypos < -2800) o_ypos += 16;
        }
        o_yscale = o_xscale = 120 + o_jello / 30;
        o_zscale = 120 - o_jello / 30;
        a = o_jello;
        o_jello = (s16)(o_jello + o_jelloa);
        if ((a < 0 && o_jello > 0) || (a > 0 && o_jello < 0)) o_jelloa = (s16)(o_jelloa * 5) / 6;
        a = o_jello / 20;
        o_jelloa = (s16)(o_jelloa - a);
    }
    if (o_frame > 1280 + 789) {
        b = 1280 + 789 + 64 - o_frame; if (b < 0) b = 0;
        for (a = 0; a < 48; a++) o_pal[a] = (u8)(o_backpal[a] * b / 64);
    } else if (o_frame > 700) {
        if (o_frame < 765) {
            b = 764 - o_frame; if (b < 0) b = 0;
            for (a = 0; a < 48; a++) o_pal[a] = (u8)(o_backpal[a] * b / 64);
        } else if (o_frame < 790) {
            y = 150 + (o_frame - 765) * 2;
            memset(o_bgpic + y * 320, 0, 640);
            memset(o_vram + y * 320, 0, 640);
            if (o_frame > 785) for (a = 0; a < 16; a++) {
                r = g = b = 0;
                if (a & 1) r += 10;
                if (a & 2) r += 30;
                if (a & 4) r += 20;
                if (a & 8) { r += 16; g += 16; b += 16; }
                if (r > 63) r = 63; if (g > 63) g = 63; if (b > 63) b = 63;
                o_backpal[a * 3] = r; o_backpal[a * 3 + 1] = g; o_backpal[a * 3 + 2] = b;
            }
        } else if (o_frame < 795) {
            memcpy(o_pal, o_backpal, 48);
        }
    }
}

static s32 o_pts2[1 + 256 * 3], o_pts2b[1 + 256 * 3];
static void o_render(void)     /* MAIN.C:586-638 */
{
    s16 m[9];
    o_ng_init();
    o_nvis = 0;
    if (o_xscale > 4) {
        o_glz2 = 0;
        o_cmatrix_yxz(o_rx, o_ry, o_rz, m);
        o_setmatrix(m, 0, 0, 0);
        o_pts2b[0] = 0; o_rotlist(o_pts2b, o_points);
        memset(m, 0, sizeof m);
        m[0] = (s16)(o_xscale * 64); m[4] = (s16)(o_yscale * 64); m[8] = (s16)(o_zscale * 64);
        o_setmatrix(m, 0 + o_oxp, o_ypos + 1500 + o_oyp, o_zpos + o_ozp);
        o_pts2[0] = 0; o_rotlist(o_pts2, o_pts2b);
        if (o_frame < 800) o_cliplist(o_pts2);
        o_p3[0] = 0; o_p3[1] = 0; o_projlist(o_p3, o_pts2);
        o_ceasypolylist(o_polylist, o_epolys, o_p3);
        o_newgroup1(o_polylist);
    }
    if (o_nvis > st_maxvis) st_maxvis = o_nvis;
    if (o_frame > 800 && o_bscale > 4) {
        o_glz2 = 1;
        o_cmatrix_yxz(3600 - o_rx / 3, 3600 - o_ry / 3, 3600 - o_rz / 3, m);
        o_setmatrix(m, 0, 0, 0);
        o_pts2b[0] = 0; o_rotlist(o_pts2b, o_pointsb);
        memset(m, 0, sizeof m);
        m[0] = m[4] = m[8] = (s16)(o_bscale * 64);
        o_setmatrix(m, 0 + o_oxb, o_ypos + 1500 + o_oyb, o_zpos + o_ozb);
        o_pts2[0] = 0; o_rotlist(o_pts2, o_pts2b);
        o_p3[0] = 0; o_p3[1] = 0; o_projlist(o_p3, o_pts2);
        o_ceasypolylist(o_polylist, o_epolysb, o_p3);
        o_newgroup1(o_polylist);
    }
    o_pass2();
    o_pass3();
    memcpy(o_dac, o_pal, 48);   /* the copper at the next VBlank */
}
