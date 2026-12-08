/* Host check of sh/part_plz.c against a reference written from the
 * original's asm / C (VGA planes, pages, copper) and, for the cube's
 * geometry, the C++ version's calculate (Parts/PLZ/PLZ.cpp:540-700).
 * Every frame the part draws: the shown picture (through the line table)
 * against the reference's VGA screen, and the DAC. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <stdint.h>
#include "part_plz.c"

static u8 *rom;
static u8 *mem = (u8 *)0x24000000;
static u8 front[131072];
u32 part_work[PART_WORK_BYTES / 4];
u8 demo_dac[768];
shared_block g_shared;
u32 split_lo, split_hi, split_from, split_tag;
static int split_rand;
void split_post(u32 kind, u32 a, const void *b, u32 n)
{
    (void)b; split_tag = 0x10000;
    static u32 lcg = 1; lcg = lcg * 1103515245u + 12345u;
    u32 k = split_rand ? (lcg >> 16) % (n + 1) : n;
    if (kind != JOB_PLZ) { printf("bad job\n"); exit(1); }
    for (u32 u = n; u > k; u--) { if (a) cube_unit(u - 1); else plz_unit(u - 1); }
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
    if (i == 30 || i == 31 || i == 33 || i == 34 || i == 35) {   /* BE s16 */
        if (!conv[i]) {
            conv[i] = malloc(n);
            for (u32 k = 0; k < n; k += 2) { conv[i][k] = p[k + 1]; conv[i][k + 1] = p[k]; }
        }
        return conv[i];
    }
    return p;
}
static int mus = 0;
int demo_musplus(void) { return mus; }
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
static u16 cram[256];
void video_set_palette(const u16 *pal, int first, int n) { for (int i = 0; i < n; i++) cram[first + i] = pal[i]; }
void video_fill(u8 c) { memset(mem + IMG_BYTE, c, 64000); }
void video_set_border(u8 c) { memset(mem + BLACK_BYTE, c, 320); }
void video_std_lines(void) {}

/* the 320 x 200 picture a frame buffer shows (lines 12..211) */
/* (the host is little-endian: the line table is read as the part wrote
 * it; swap16: the plasma's 16 / 32-bit pixel words, whose two halves are
 * the same, back to the 32X's byte order) */
static void shown(const u8 *fb, u8 *out, int swap16)
{
    for (int j = 0; j < 200; j++) {
        u32 w = ((const u16 *)fb)[j + 12];
        const u8 *l = fb + 2 * w;
        for (int x = 0; x < 320; x++)
            out[j * 320 + x] = swap16 && 2 * w != BLACK_BYTE ? l[x ^ 1] : l[x];
    }
}

/* ======== reference: the original ======== */

/* ASMYT.ASM's segment poro: psini (bytes), lsini4, lsini16 (LE words) */
static u8 poro[65536];
static int poro_bad;
static u8 rb8(u32 a) { a &= 0xFFFF; if (a >= 49152) poro_bad++; return poro[a]; }
static u16 rw16(u32 a) { return (u16)(rb8(a) | rb8(a + 1) << 8); }
static u8 vga[4][65536];
static void vga_clear(void) { memset(vga, 0, sizeof vga); }

static u16 lc1[84], lc2[84], lc3[84], lc4[84];
static void r_setplzparas(int c1, int c2, int c3, int c4)
{
    for (int c = 0; c < 84; c++) {
        lc1[c] = (u16)(c1 + 0 + c * 8);
        lc2[c] = (u16)(c2 * 2 + 32768 - c * 8 + 80 * 8);
        lc3[c] = (u16)(c3 + 0 - c * 4 + 80 * 4);
        lc4[c] = (u16)(c4 * 2 + 16384 + c * 32);
    }
}
static void r_plzline(int y, u32 vseg, int mask)
{
    u32 si = (u32)y * 2, di = si;
    u32 base = (vseg - 0xa000) * 16;
    for (int c = 0; c < 84; c++) {
        u16 bx = rw16(si + lc2[c]);
        u8 v = rb8((u32)lc1[c] + bx);
        bx = rw16((u32)lc4[c] + di);
        v = (u8)(v + rb8((u32)bx + di + lc3[c]));
        for (int p = 0; p < 4; p++)
            if (mask >> p & 1) vga[p][(base + c) & 0xFFFF] = v;
    }
}

/* COPPER.ASM state */
static struct {
    s16 k[4], l[4], ik[4], il[4];
    u16 drop; int lc, scrl, scrl_set, plz, do_pal; u8 pompi;
    const u8 *pal; const s16 *fp; u8 fadepal[1536];
    int curpal, ttptr; s16 pals[6][768]; u8 dac[768];
} R;
static u8 r_ptau[256];
static void r_init_plz(void)
{
    int a; s16 *pp;
    memset(R.pals, 0, sizeof R.pals);
    pp = &R.pals[0][3];
    for (a = 1; a < 64; a++) *pp++ = r_ptau[a], *pp++ = r_ptau[0], *pp++ = r_ptau[0];
    for (a = 0; a < 64; a++) *pp++ = r_ptau[63 - a], *pp++ = r_ptau[0], *pp++ = r_ptau[0];
    for (a = 0; a < 64; a++) *pp++ = r_ptau[0], *pp++ = r_ptau[0], *pp++ = r_ptau[a];
    for (a = 0; a < 64; a++) *pp++ = r_ptau[a], *pp++ = r_ptau[0], *pp++ = r_ptau[63 - a];
    pp = &R.pals[1][3];
    for (a = 1; a < 64; a++) *pp++ = r_ptau[a], *pp++ = r_ptau[0], *pp++ = r_ptau[0];
    for (a = 0; a < 64; a++) *pp++ = r_ptau[63 - a], *pp++ = r_ptau[0], *pp++ = r_ptau[a];
    for (a = 0; a < 64; a++) *pp++ = r_ptau[0], *pp++ = r_ptau[a], *pp++ = r_ptau[63 - a];
    for (a = 0; a < 64; a++) *pp++ = r_ptau[a], *pp++ = r_ptau[63], *pp++ = r_ptau[a];
    pp = &R.pals[3][3];
    for (a = 1; a < 64; a++) *pp++ = r_ptau[a], *pp++ = r_ptau[0], *pp++ = r_ptau[0];
    for (a = 0; a < 64; a++) *pp++ = r_ptau[63], *pp++ = r_ptau[a], *pp++ = r_ptau[a];
    for (a = 0; a < 64; a++) *pp++ = r_ptau[63 - a], *pp++ = r_ptau[63 - a], *pp++ = r_ptau[63];
    for (a = 0; a < 64; a++) *pp++ = r_ptau[0], *pp++ = r_ptau[0], *pp++ = r_ptau[63];
    pp = &R.pals[2][3];
    for (a = 1; a < 64; a++) *pp++ = r_ptau[0] / 2, *pp++ = r_ptau[0] / 2, *pp++ = r_ptau[0] / 2;
    for (a = 0; a < 64; a++) *pp++ = r_ptau[a] / 2, *pp++ = r_ptau[a] / 2, *pp++ = r_ptau[a] / 2;
    for (a = 0; a < 64; a++) *pp++ = r_ptau[63 - a] / 2, *pp++ = r_ptau[63 - a] / 2, *pp++ = r_ptau[63 - a] / 2;
    for (a = 0; a < 64; a++) *pp++ = r_ptau[0] / 2, *pp++ = r_ptau[0] / 2, *pp++ = r_ptau[0] / 2;
    pp = &R.pals[4][3];
    for (a = 1; a < 75; a++) *pp++ = r_ptau[63 - a * 64 / 75], *pp++ = r_ptau[63 - a * 64 / 75], *pp++ = r_ptau[63 - a * 64 / 75];
    for (a = 0; a < 106; a++) *pp++ = 0, *pp++ = 0, *pp++ = 0;
    for (a = 0; a < 75; a++) *pp++ = r_ptau[a * 64 / 75] * 8 / 10, *pp++ = r_ptau[a * 64 / 75] * 9 / 10, *pp++ = r_ptau[a * 64 / 75];
    pp = R.pals[0];
    for (a = 0; a < 768; a++, pp++) *pp = (s16)((*pp - 63) * 2);
    for (a = 768; a < 768 * 5; a++, pp++) *pp = (s16)(*pp * 8);
}
static const int r_inittable[10][8] = {
    {1000,2000,3000,4000,3500,2300,3900,3670}, {1000,2000,4000,4000,1500,2300,3900,1670},
    {3500,1000,3000,1000,3500,3300,2900,2670}, {1000,2000,3000,4000,3500,2300,3900,3670},
    {1000,2000,3000,4000,3500,2300,3900,3670}, {1000,2000,3000,4000,3500,2300,3900,3670}};
static const int r_timetable[10] = {64*6*2-45,64*6*4-45,64*6*5-45,64*6*6-45,64*6*7+90,0};
static void r_initpparas(void) { for (int i = 0; i < 4; i++) { R.l[i] = R.il[i]; R.k[i] = R.ik[i]; } }
/* copper2 as the asm (pompota only at a call's first step, the port's
 * mapping) */
static void r_copper2(int first)
{
    if (R.do_pal) { memcpy(R.dac, R.pal, 768); R.do_pal = 0; }
    if (R.plz) {
        if (first) {
            R.scrl_set = R.scrl;            /* copper1 before: the pan set */
            /* pompota */
            R.scrl = 4; int ax = 0x3c18; R.pompi++;
            if (R.pompi & 1) { R.scrl = 0; ax = 0x3d18; }
            R.lc = ax >> 8;
        }
        /* moveplz */
        R.k[0] = (R.k[0] - 3) & 4095; R.k[1] = (R.k[1] - 2) & 4095; R.k[2] = (R.k[2] + 1) & 4095; R.k[3] = (R.k[3] + 2) & 4095;
        R.l[0] = (R.l[0] - 1) & 4095; R.l[1] = (R.l[1] - 2) & 4095; R.l[2] = (R.l[2] + 2) & 4095; R.l[3] = (R.l[3] + 3) & 4095;
    }
    if (R.drop) {
        R.drop++;
        if (!(R.drop > 64)) { int c = R.drop; R.lc = c * c / 4 * 43 / 128 + 60; return; }
        if (R.drop >= 256) { R.drop = 0; return; }
        if (!(R.drop >= 128) && R.drop > 64 + 32) { R.drop = 0; return; }
        R.pal = R.fadepal; R.do_pal = 1;
        if (R.drop == 65) { R.lc = 0x90 | 0x100; r_initpparas(); return; }
        R.lc = 0x3c;
        for (int i = 0; i < 768; i++) {
            u16 ax = (u16)R.fp[i];
            unsigned lo = R.fadepal[768 + i] + (ax & 255);
            R.fadepal[768 + i] = (u8)lo;
            R.fadepal[i] = (u8)(R.fadepal[i] + (ax >> 8) + (lo >> 8));
        }
    }
}
static void r_plz_draw(void)
{
    r_setplzparas(R.k[0], R.k[1], R.k[2], R.k[3]);
    for (int y = 0; y < 280; y += 2) r_plzline(y, 0xa000 + y * 6, 0x0a);
    r_setplzparas(R.l[0], R.l[1], R.l[2], R.l[3]);
    for (int y = 1; y < 280; y += 2) r_plzline(y, 0xa000 + y * 6, 0x0a);
    r_setplzparas(R.k[0], R.k[1], R.k[2], R.k[3]);
    for (int y = 1; y < 280; y += 2) r_plzline(y, 0xa000 + y * 6, 0x05);
    r_setplzparas(R.l[0], R.l[1], R.l[2], R.l[3]);
    for (int y = 0; y < 280; y += 2) r_plzline(y, 0xa000 + y * 6, 0x05);
}
/* the 400-line screen at line Y, pixel X: start 96 * (682 - 400) above the
 * line compare, 0 after it; 96 bytes a row; pel pan */
static u8 r_plz_pixel(int Y, int X)
{
    u32 a; int x = X + R.scrl_set / 2;
    if (Y <= R.lc) a = 96 * (682 - 400) + (u32)Y * 96;
    else a = (u32)(Y - R.lc - 1) * 96;
    return vga[x & 3][(a + (x >> 2)) & 0xFFFF];
}

/* ---- the cube: geometry as the C++ version (int = 32 bits), getspl
 * with the original's floor (cpp_round = 1: the C++ version's) ---- */
static int cpp_round;
static const s16 *r_sinit, *r_spline, *r_buu;
static int c_tx, c_ty, c_dis, c_kx, c_ky, c_kz, c_lkx, c_lky, c_lsx, c_lsy, c_lsz;
static int c_cxx, c_cxy, c_cxz, c_cyx, c_cyy, c_cyz, c_czx, c_czy, c_czz;
static int c_xx[8], c_yy[8], c_zz[8], c_xxx[8], c_yyy[8];
static int c_pt[6], c_polys, c_lsrc[6], c_lls[6];
static u8 c_fpal[768], c_pal[768];
static void c_getspl(int where)
{
    unsigned idx4 = (unsigned)((where >> 8) & 0xFFFF), t = where & 0xFF;
    int out[8];
    for (int comp = 0; comp < 8; comp++) {
        int32_t s = 0;
        s += (int32_t)r_buu[(idx4 + 3) * 8 + comp] * r_spline[t];
        s += (int32_t)r_buu[(idx4 + 2) * 8 + comp] * r_spline[t + 256];
        s += (int32_t)r_buu[(idx4 + 1) * 8 + comp] * r_spline[t + 512];
        s += (int32_t)r_buu[(idx4 + 0) * 8 + comp] * r_spline[t + 768];
        out[comp] = cpp_round ? (short)((s + (s >= 0 ? 0 : ((1L << 15) - 1))) >> 15) : (short)(s >> 15);
    }
    c_tx = out[0]; c_ty = out[1]; c_dis = out[2]; c_kx = out[3]; c_ky = out[4]; c_kz = out[5]; c_lkx = out[6]; c_lky = out[7];
}
static void c_calculate(int frames)
{
    c_getspl(4 * 256 + frames * 4);
    c_kx &= 1023; c_ky &= 1023; c_kz &= 1023; c_lkx &= 1023; c_lky &= 1023;
    const s16 *si = r_sinit, *ko = r_sinit + 256;
    c_lsy = ko[c_lkx] >> 8;
    c_lsx = (si[c_lkx] >> 8) * (si[c_lky] >> 8) >> 7;
    c_lsz = (si[c_lkx] >> 8) * (ko[c_lky] >> 8) >> 7;
    int32_t SX = si[c_kx], SY = si[c_ky], SZ = si[c_kz], CX = ko[c_kx], CY = ko[c_ky], CZ = ko[c_kz];
    c_cxx = CY * CZ >> 22; c_cxy = CY * SZ >> 22; c_cxz = -SY >> 7;
    c_cyx = ((((SX * CZ + 16384) >> 15) * SY - (CX * SZ)) >> 22);
    c_cyy = ((((SX * SY + 16384) >> 15) * SZ + (CX * CZ)) >> 22);
    c_cyz = CY * SX >> 22;
    c_czx = ((((CX * CZ + 16384) >> 15) * SY + SX * SZ) >> 22);
    c_czy = ((((CX * SY + 16384) >> 15) * SZ - SX * CZ) >> 22);
    c_czz = CY * CX >> 22;
    for (int a = 0; a < 8; a++) {
        int x = cube_pt[a][0], y = cube_pt[a][1], z = cube_pt[a][2];
        c_xx[a] = (((x * c_cxx >> 1) + (y * c_cxy >> 1) + (z * c_cxz >> 1)) >> 7) + c_tx;
        c_yy[a] = (((x * c_cyx >> 1) + (y * c_cyy >> 1) + (z * c_cyz >> 1)) >> 7) + c_ty;
        c_zz[a] = (((x * c_czx >> 1) + (y * c_czy >> 1) + (z * c_czz >> 1)) >> 7) + c_dis;
        c_xxx[a] = (int)((c_xx[a] * 256L) / c_zz[a] + 160 + 160);
        c_yyy[a] = (int)((c_yy[a] * 142L) / c_zz[a] + 66);
    }
    int p = 0;
    for (int a = 0; a < 6; a++) {
        const u8 *g = cube_pg[a];
        int x = c_xx[g[0]], y = c_yy[g[0]], z = c_zz[g[0]];
        int32_t ax = c_xx[g[1]] - x, ay = c_yy[g[1]] - y, az = c_zz[g[1]] - z;
        int32_t bx = c_xx[g[2]] - x, by = c_yy[g[2]] - y, bz = c_zz[g[2]] - z;
        int32_t nx = ay * bz - az * by, ny = az * bx - ax * bz, nz = ax * by - ay * bx;
        int32_t s = -x * nx + -y * ny + -z * nz;
        if (s > 0) continue;
        s = (c_lsx * nx + c_lsy * ny + c_lsz * nz) / 250000 + 32;
        c_lsrc[p] = s;
        int c = g[4];
        if (c_lls[p] != c_lsrc[p]) {
            for (int i = 0; i < 192; i++) c_fpal[c * 192 + i] = (u8)((u16)(c_pal[c * 192 + i] * (u8)c_lsrc[p]) >> 6);
            c_lls[p] = c_lsrc[p];
        }
        c_pt[p++] = a;
    }
    c_polys = p;
}

/* ---- PLZFILL.C do_poly, PLZA.ASM do_block / do_clear on the VGA ---- */
static u8 *r_kuva1;     /* 64 rows, then rows beyond: flagged */
static s8 r_dist[128];
static int tex_bad;
static u32 to_off; static int clrtau[8][256][2], clrptr;
static int *ctp;        /* clrtau[clrptr] + yy (index) */
static int yyv; static int32_t xx1, xx2, ax1, ax2, txx1, txy1, txx2, txy2, tax1, tay1, tax2, tay2;
static int colsel, ddv;
static u8 r_dseg(u32 bx) { u32 a = (u32)ddv * 256 + (bx & 0xFFFF); if (a >= 32768) tex_bad++; return (u8)r_dist[(a >> 8) & 127]; }
static u8 r_from(u32 o) { o &= 0xFFFF; if (o >= 16384) { tex_bad++; o &= 16383; } return (u8)(r_kuva1[o] + colsel); }
static void vwrite(u32 off, int mask, u8 v)
{
    for (int p = 0; p < 4; p++) if (mask >> p & 1) vga[p][off & 0xFFFF] = v;
}
static const u8 smask[4] = {15, 14, 12, 8}, emask[4] = {1, 3, 7, 15};
static void r_do_block(int ycount)
{
    u16 linecount = (u16)ycount;
    if (!linecount) return;
    u32 di = to_off;
    for (;;) {
        if ((s16)yyv < 0) goto endline;
        if ((s16)yyv >= 134) return;
        {
            int *ct = &clrtau[clrptr][0][0] + 2 * yyv;
            u16 ax = (u16)((u32)xx2 >> 16);
            if (!(ax > (u16)ct[0])) ct[0] = ax;
            u16 l = ax; ax >>= 2; di = (to_off + ax) & 0xFFFF;
            u16 si = (u16)((u32)xx1 >> 16);
            if (!(si < (u16)ct[1])) ct[1] = si;
            u16 r = si; si >>= 2;
            if (si < ax) goto endline;
            si = (u16)(si - ax);
            if (si == 0) {                      /* @@singlebyte */
                u32 bx = (((u32)txy2 >> 16) & 255) << 8 | (((u32)txx2 >> 16) & 255);
                u8 cl = r_from(bx + r_dseg(bx));
                vwrite(di, smask[l & 3] & emask[r & 3], cl);
                goto endline;
            }
            u16 bp = si; si--;
            if (si != 0) {
                int32_t esi = (s16)si;
                int32_t addy = (txy2 - txy1) / esi;
                uint32_t ecx = (uint32_t)addy;
                int32_t addx = (txx2 - txx1) / esi;
                uint32_t eax = (uint32_t)addx;
                uint32_t edx = ecx;
                edx = edx << 16 | edx >> 16;
                edx = (edx & 0xFFFF00FF) | (edx & 0xFF) << 8;          /* mov dh, dl */
                eax = eax << 16 | eax >> 16;
                edx = (edx & 0xFFFFFF00) | (eax & 0xFF);                /* mov dl, al */
                if (edx & 0x80) edx = (edx & 0xFFFF00FF) | (((edx >> 8) - 1) & 0xFF) << 8;
                uint32_t ebx = (uint32_t)(u16)((u32)txy1) << 16 | (u16)((u32)txx1 >> 16);   /* [txy1-2] */
                ebx = (ebx & 0xFFFF00FF) | (((u32)txy1 >> 16) & 255) << 8;
                ebx = (ebx & 0xFFFFFF00) | (((u32)txx1 >> 16) & 255);
                #define T_STEP(dst8) do { \
                    u32 s_ = r_dseg(ebx); \
                    uint64_t c_ = (uint64_t)ecx + eax; ecx = (u32)c_; int cf = (int)(c_ >> 32); \
                    u8 t_ = r_from((ebx & 0xFFFF) + s_); \
                    dst8; \
                    uint64_t d_ = (uint64_t)ebx + edx + (unsigned)cf; ebx = (u32)d_; int cf2 = (int)(d_ >> 32); \
                    ebx = (ebx & 0xFFFF00FF) | ((((ebx >> 8) + cf2) & 255) << 8); \
                } while (0)
                int jidx;
                if (si & 1) {
                    u8 t; T_STEP((t = t_, eax = (eax & 0xFFFFFF00) | t_));
                    vwrite(di + bp - 1, 15, t);
                    jidx = (bp - 2) / 2;
                } else jidx = si / 2;
                for (int c = jidx; c >= 1; c--) {
                    T_STEP(eax = (eax & 0xFFFF00FF) | (u32)t_ << 8);
                    T_STEP(eax = (eax & 0xFFFFFF00) | t_);
                    vwrite(di + c * 2 - 1, 15, (u8)eax);
                    vwrite(di + c * 2, 15, (u8)(eax >> 8));
                }
            }
            {                                   /* @@twobyte */
                u32 bx = (((u32)txy2 >> 16) & 255) << 8 | (((u32)txx2 >> 16) & 255);
                u8 cl = r_from(bx + r_dseg(bx));
                bx = (((u32)txy1 >> 16) & 255) << 8 | (((u32)txx1 >> 16) & 255);
                u8 ch = r_from(bx + r_dseg(bx));
                vwrite(di, smask[l & 3], cl);
                vwrite(di + bp, emask[r & 3], ch);
            }
        }
endline:
        to_off = (to_off + 160) & 0xFFFF; di = to_off;
        yyv++;
        xx1 += ax1; xx2 += ax2; txy1 += tay1; txx1 += tax1; txy2 += tay2; txx2 += tax2;
        if (--linecount == 0) return;
    }
}
static const int r_txt[4][2] = {{64,4},{190,4},{190,60},{64,60}};
static u32 r_vmem;
static void r_do_poly(int *x, int *y, int color, int dd)
{
    int a, n, m, s1, s2, d1, d2, dx1, dy1, dx2, dy2;
    dd = (dd + 1) & 63;
    for (n = 0, a = 1; a < 4; a++) if (y[a] < y[n]) n = a;
#define E1 dx1 = x[d1] - x[s1]; dy1 = y[d1] - y[s1]; if (dy1 == 0) dy1++; ax1 = 65536 * dx1 / dy1; \
    xx1 = (int32_t)((u32)x[s1] << 16) + 0x8000; txx1 = (r_txt[s1][0] << 16) + 0x8000; txy1 = (r_txt[s1][1] << 16) + 0x8000; \
    tax1 = 65536 * (r_txt[d1][0] - r_txt[s1][0]) / dy1; tay1 = 65536 * (r_txt[d1][1] - r_txt[s1][1]) / dy1;
#define E2 dx2 = x[d2] - x[s2]; dy2 = y[d2] - y[s2]; if (dy2 == 0) dy2++; ax2 = 65536 * dx2 / dy2; \
    xx2 = (int32_t)((u32)x[s2] << 16) + 0x8000; txx2 = (r_txt[s2][0] << 16) + 0x8000; txy2 = (r_txt[s2][1] << 16) + 0x8000; \
    tax2 = 65536 * (r_txt[d2][0] - r_txt[s2][0]) / dy2; tay2 = 65536 * (r_txt[d2][1] - r_txt[s2][1]) / dy2;
    s1 = n; s2 = n; d1 = (s1 + 1) & 3; d2 = (s2 - 1) & 3;
    E1 E2
    yyv = y[s1];
    colsel = (int[]){0, 64, 128, 0}[color];
    to_off = (r_vmem + (u32)(yyv * 160)) & 0xFFFF;
    ddv = dd;
    for (n = 0; n < 4;) {
        m = y[d1] < y[d2] ? y[d1] : y[d2];
        if (m - yyv < 0) { printf("negative block\n"); exit(1); }
        r_do_block(m - yyv); yyv = m;
        if (y[d1] == y[d2]) { s1 = d1; d1 = (s1 + 1) & 3; s2 = d2; d2 = (s2 - 1) & 3; n += 2; E1 E2 }
        else if (y[d1] < y[d2]) { s1 = d1; d1 = (s1 + 1) & 3; n++; E1 }
        else { s2 = d2; d2 = (s2 - 1) & 3; n++; E2 }
    }
}
static void r_do_clear(void)
{
    int (*ot)[2] = clrtau[(clrptr - 3) & 7], (*nt)[2] = clrtau[clrptr];
    clrptr = (clrptr + 1) & 7;
    u32 dx = r_vmem;            /* dl = [es:0] = 0 (checked below) */
    for (int r = 0; r <= 134; r++, dx += 160) {
        if (ot[r][0] != 640) {
            int di = ot[r][0] >> 2, cx = (nt[r][0] >> 2) - di;
            if (cx >= 0) for (int i = 0; i < cx; i++) vwrite(dx + di + i, 15, 0);
            di = nt[r][1] >> 2; cx = (ot[r][1] >> 2) - di;
            if (cx >= 0) for (int i = 0; i < cx; i++) vwrite(dx + di + 1 + i, 15, 0);
        }
        ot[r][0] = 640; ot[r][1] = 0;
    }
    for (int r = 0; r < 134; r++) {
        int bx = nt[r][0] - 1;
        vwrite(r_vmem + r * 160 + (bx >> 2), emask[bx & 3], 0);
        bx = nt[r][1] + 1;
        vwrite(r_vmem + r * 160 + (bx >> 2), smask[bx & 3], 0);
    }
}
static int r_page;
static void r_vect_frame(int frames)
{
    r_page = (r_page + 1) % 6;
    r_vmem = (u32[]){0, 0x5500, 0xaa00, 0, 0x5500, 0xaa00}[r_page];
    c_calculate(frames);
    for (int a = 0; a < c_polys; a++) {
        const u8 *g = cube_pg[c_pt[a]];
        int x[4], y[4];
        for (int i = 0; i < 4; i++) { x[i] = c_xxx[g[i]] + (r_page & 1) * 2; y[i] = c_yyy[g[i]]; }
        r_do_poly(x, y, g[4], frames & 63);
    }
    r_do_clear();
}
static u8 r_vect_pixel(int j, int X)
{
    int sh = (r_page & 1) ? 2 : 0, row = 2 * j / 3, x = X + sh;
    return vga[x & 3][(r_vmem + 40 + row * 160 + (x >> 2)) & 0xFFFF];
}

/* ======== the run ======== */
int main(int argc, char **argv)
{
    if (argc < 2) return 1;
    split_rand = argc > 2;
    FILE *f = fopen(argv[1], "rb");
    rom = malloc(4 << 20); fread(rom, 1, 4 << 20, f); fclose(f);
    if (mmap((void *)0x24000000, 131072, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) == MAP_FAILED) return 2;
    memcpy(poro, demo_data(29, 0), 16384);
    { const u8 *p = rom + be32(rom + 0x40000 + 8 + 30 * 12); for (int i = 0; i < 16384; i += 2) { poro[16384 + i] = p[i + 1]; poro[16384 + i + 1] = p[i]; } }
    { const u8 *p = rom + be32(rom + 0x40000 + 8 + 31 * 12); for (int i = 0; i < 16384; i += 2) { poro[32768 + i] = p[i + 1]; poro[32768 + i + 1] = p[i]; } }
    { const u8 *p = demo_data(32, 0); for (int i = 0; i < 129; i++) r_ptau[i] = p[i]; }
    r_sinit = (const s16 *)demo_data(33, 0); r_spline = (const s16 *)demo_data(34, 0); r_buu = (const s16 *)demo_data(35, 0);
    r_kuva1 = (u8 *)demo_data(36, 0); for (int i = 0; i < 128; i++) r_dist[i] = (s8)r_kuva1[16384 + i];
    if (getenv("KUVA_MAX")) { int mx = 0, mn = 255; for (int i = 0; i < 16384; i++) { if (r_kuva1[i] > mx) mx = r_kuva1[i]; if (r_kuva1[i] < mn) mn = r_kuva1[i]; } printf("kuva min %d max %d\n", mn, mx); }

    plz_init();
    static u8 got[64000];
    u32 acc = 0, tick_acc = 0;
    long frames_cmp = 0, pix_bad = 0, pal_bad = 0, frames_bad = 0, geo_bad = 0, geo_cpp = 0;
    int ref_started = 0, ref_end = 0, ref_vect = 0, r_frames = 0, vect_calls = 0;
    int t_end = -1;
    for (long call = 0; call < 20000; call++) {
        acc += 7; u32 s = acc / 6; acc -= s * 6;
        tick_acc += 50; g_shared.s_tick_count += tick_acc / 60; tick_acc %= 60;   /* 50 Hz ticks */
        /* music: >= 0 for the plasma; 13 for the cube some frames after
         * its start; the end window after 1700 cube calls */
        if (phase == P_VWAIT) mus = (++ref_vect > 20) ? 13 : -20;
        else if (phase == P_VECT) mus = vect_calls > 1700 ? -3 : (vect_calls > 1690 ? -8 : 20);
        if (fpend) do_flip();
        int ph0 = phase;
        int end = plz_frame(s);
        if (end) { printf("part ended at call %ld\n", call); break; }
        /* the reference, the same steps */
        if (ph0 == P_WAIT && phase == P_PLZ) {
            vga_clear();
            memset(&R, 0, sizeof R); r_init_plz(); memset(R.dac, 63, 768);
            for (int i = 0; i < 4; i++) { R.il[i] = r_inittable[0][i]; R.ik[i] = r_inittable[0][4 + i]; }
            r_initpparas();
            R.plz = 1; R.lc = 60; R.drop = 128; R.curpal = 0; R.fp = R.pals[R.curpal++];
            ref_started = 1;
            continue;
        }
        if (ph0 == P_PLZ || ph0 == P_PLZ_END1) {
            for (u32 i = 0; i < s; i++) r_copper2(i == 0);
            if (ph0 == P_PLZ) {
                if ((int)(g_shared.s_tick_count - mframe0) > r_timetable[R.ttptr]) {
                    memset(R.fadepal, 0, 768); R.drop = 1; R.fp = R.pals[R.curpal++]; R.ttptr++;
                    for (int i = 0; i < 4; i++) { R.il[i] = r_inittable[R.ttptr][i]; R.ik[i] = r_inittable[R.ttptr][4 + i]; }
                }
                if (R.curpal == 4 && R.drop > 64) { R.drop = 0; ref_end = 1; t_end = (int)call; }
            }
            r_plz_draw();
            /* compare */
            if (!fpend) { printf("no flip at call %ld\n", call); return 1; }
            shown(mem, got, 1);
            long bad = 0;
            for (int j = 0; j < 200; j++) for (int X = 0; X < 320; X++)
                if (got[j * 320 + X] != r_plz_pixel(2 * j, X)) { if (bad < 3 && frames_bad < 3) printf("plz call %ld j %d X %d got %d ref %d (lc %d pan %d)\n", call, j, X, got[j*320+X], r_plz_pixel(2*j, X), R.lc, R.scrl_set); bad++; }
            for (int i = 0; i < 768; i++) if ((demo_dac[i] & 63) != (R.dac[i] & 63)) { if (pal_bad < 3) printf("pal call %ld i %d got %d ref %d\n", call, i, demo_dac[i], R.dac[i]); pal_bad++; }
            { long nz = 0; for (int i = 0; i < 64000; i++) nz += got[i] != 0; if (call % 300 == 0) printf("plz call %ld lc %d pan %d drop %d nonzero %ld\n", call, R.lc, R.scrl_set, R.drop, nz); }
            if (getenv("PLZ_MOTION")) {
                static u8 prev[64000]; static int have; static long acc_d; static int nacc;
                long dd = 0; for (int i = 0; i < 64000; i++) dd += got[i] != prev[i];
                if (have) { acc_d += dd; nacc++; }
                memcpy(prev, got, 64000); have = 1;
                if (nacc == 30) { printf("motion call %ld avg changed px %ld lc %d drop %d\n", call, acc_d / 30, R.lc, R.drop); acc_d = 0; nacc = 0; }
            }
            frames_cmp++; pix_bad += bad; if (bad) frames_bad++;
            continue;
        }
        if (ph0 == P_PLZ_END2) {
            for (u32 i = 0; i < s; i++) r_copper2(i == 0);
            vga_clear(); memset(clrtau, 0, sizeof clrtau);
            for (int a = 0; a < 8 * 256; a++) { clrtau[0][a][0] = 640; clrtau[0][a][1] = 0; }
            clrptr = 0; r_page = 0; r_frames = 0;
            memcpy(c_pal, cpal, 768); memset(c_fpal, 0, 768); memset(c_lls, 0, sizeof c_lls);
            continue;
        }
        if (ph0 == P_VECT && phase == P_VECT) {
            vect_calls++;
            r_frames += (int)s;
            r_vect_frame(r_frames);
            if (vga[0][0] | vga[1][0] | vga[2][0] | vga[3][0]) { printf("latch byte not 0\n"); return 1; }
            /* geometry against the part's */
            for (int a = 0; a < 8; a++) if (c_xxx[a] != pxxx[a] || c_yyy[a] != pyyy[a]) { geo_bad++; break; }
            { int save = cpp_round; cpp_round = 1; int xs[8], ys[8]; memcpy(xs, c_xxx, sizeof xs); memcpy(ys, c_yyy, sizeof ys);
              int sl[6]; memcpy(sl, c_lls, sizeof sl); u8 sf[768]; memcpy(sf, c_fpal, 768);
              c_calculate(r_frames);
              for (int a = 0; a < 8; a++) if (c_xxx[a] != xs[a] || c_yyy[a] != ys[a]) { geo_cpp++; break; }
              memcpy(c_xxx, xs, sizeof xs); memcpy(c_yyy, ys, sizeof ys); memcpy(c_lls, sl, sizeof sl); memcpy(c_fpal, sf, 768); cpp_round = save; }
            if (!fpend) { printf("no flip at call %ld\n", call); return 1; }
            shown(mem, got, 0);
            long bad = 0;
            for (int j = 0; j < 200; j++) for (int X = 0; X < 320; X++) {
                u8 r = r_vect_pixel(j, X);
                if (got[j * 320 + X] != r) { if (bad < 3 && frames_bad < 6) printf("cube call %ld j %d X %d got %d ref %d page %d\n", call, j, X, got[j*320+X], r, r_page); bad++; }
            }
            for (int i = 0; i < 768; i++) if ((demo_dac[i] & 63) != (c_fpal[i] & 63)) { if (pal_bad < 3) printf("cpal call %ld i %d got %d ref %d\n", call, i, demo_dac[i], c_fpal[i]); pal_bad++; }
            { long nz = 0; for (int i = 0; i < 64000; i++) nz += got[i] != 0; if (vect_calls % 200 == 0) printf("cube call %ld page %d polys %d nonzero %ld\n", call, r_page, c_polys, nz);
              if (getenv("CUBE_AREA")) { static long hist[17]; static long sum, n, mx; sum += nz; n++; if (nz > mx) mx = nz; hist[nz / 4000]++;
                if (vect_calls % 100 == 0) printf("area calls %d..: frame %ld nz %ld polys %d\n", vect_calls, call, nz, c_polys);
                if (vect_calls == 1700) { printf("area avg %ld max %ld\n", sum / n, mx); for (int i = 0; i < 17; i++) printf("  %5d..: %ld\n", i * 4000, hist[i]); } } }
            frames_cmp++; pix_bad += bad; if (bad) frames_bad++;
        }
    }
    printf("frames %ld, frames differing %ld, pixels %ld, dac %ld; poro out %d, texture out %d\n",
           frames_cmp, frames_bad, pix_bad, pal_bad, poro_bad, tex_bad);
    printf("cube: frames %d (70 Hz %d); vertices differing from the reference %ld; with C++ getspl rounding %ld frames\n",
           vect_calls, r_frames, geo_bad, geo_cpp);
    printf("plasma end at call %d (started %d)\n", t_end, ref_started);
    return 0;
}
