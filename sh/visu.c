/*
 * The VISU 3D library (sh/visu.h): reference/SecondReality/VISU.
 *
 * Every routine follows the 386 code of the original line by line, with
 * its word sizes: 16-bit registers wrap as 16 bits (u16 / s16 here),
 * "imul dword" pairs summed with add / adc are 64-bit sums, "imul dword"
 * whose high half is not used are 32-bit products, "idiv" after a 64-bit
 * product is a 64 / 32 division (the SH7604 division unit's DVDNTH /
 * DVDNTL form, signed, toward zero as idiv).
 *
 * The polygon buffers poly1 / poly2 (ADRAW.ASM:97-102) are kept as the
 * original's 208-byte records, in the same order (poly2 right after
 * poly1), as 16-bit words: the clippers read the words before the first
 * vertex (X / Y "of vertex -1" and the GR of "vertex -1", which is the
 * last POLYVX word) and those keep the values the original has there.
 *
 * Mode X (AVIDM1.ASM, 4 planes) is drawn here as 320 bytes a line: pixel
 * x of a line is plane x & 3, byte x >> 2 there; the plane masks of
 * AVIDFILL.ASM select the same pixels as the chunky writes below.
 */
#include "visu.h"
#include "demo.h"
#include "job.h"
#include "split.h"
#include "video.h"
#ifdef PART_PROF
#include "frt.h"
#include "vbl.h"
u32 visu_prof_fill;             /* FRT counts filling (both SH2s) */
u32 visu_prof_units;            /* units the slave did */
u32 visu_prof_xf;               /* FRT counts rotating / projecting (master) */
u32 visu_prof_clr;              /* (0: the clear is in the fill units) */
u32 visu_prof_geo;              /* FRT counts drawing the objects (both) */
u32 visu_prof_sobj;             /* objects the slave drew */
u32 visu_prof_words;            /* most list words of a fill */
u32 visu_prof_redo;             /* frames drawn again (a list full) */
#endif
#ifdef U2_FLASH
u32 visu_dg_flush, visu_dg_busy, visu_dg_inorder, visu_dg_redo;
#ifdef U2_FREEZE
/* the last frame (user instruction 2026-12-09, fzd): fill units the
 * master / the slave did, polygon records in both lists, pixels the fill
 * wrote (both), VDIV calls with divisor 0 (both) */
u32 visu_fz_um, visu_fz_us, visu_fz_rec, visu_fz_wr, visu_fz_d0;
/* 2026-12-09 hardware (fzd): in the Z frames the master did 1 fill unit,
 * the slave 0, no records. The slave's U2 jobs (written by the slave
 * cache-through): all, job_kind (cached, as the slave's code reads it)
 * not the job's a (1 objects, 0 fill units: split_post's, from the
 * shared block), the same with job_kind read cache-through; [0] the
 * objects job, [1] the fill job */
u32 visu_fz_sj, visu_fz_jkc[2], visu_fz_jkm[2];
/* user instruction 2026-12-09 (fzd, the hand-over values): per job, [0]
 * objects, [1] fill units. The slave (cache-through, in SPLIT's FIN,
 * before it reports split_from; index by the job's a): job number seq,
 * its tag >> 16, job_kind as it read it, objects done, units done. The
 * master, right after SPLIT_REST: split_tag >> 16, split_lo, split_hi,
 * split_from, s_job_done, m_job, then the slave's 5 as they are then. */
#define FZ_JOB_N 11
u32 visu_fz_srec[2][5];
u32 visu_fz_job[2][FZ_JOB_N];
#include "shared.h"
static void fz_job_master(int k)
{
    volatile shared_block *sh = SHARED;
    u32 *r = visu_fz_job[k];
    r[0] = split_tag >> 16;
    r[1] = SPLIT_CT(split_lo);
    r[2] = SPLIT_CT(split_hi);
    r[3] = SPLIT_CT(split_from);
    r[4] = sh->s_job_done;
    r[5] = sh->m_job;
    for (int i = 0; i < 5; i++)
        r[6 + i] = *(volatile u32 *)CACHE_THROUGH(&visu_fz_srec[k][i]);
}
#define FZ_SREC(k, seq, tag, jk, nd) do {                               \
    volatile u32 *q_ = (volatile u32 *)CACHE_THROUGH(visu_fz_srec[k]);  \
    q_[0] = (seq); q_[1] = (tag) >> 16; q_[2] = (jk);                   \
    q_[3] = (jk) ? (nd) : 0; q_[4] = (jk) ? 0 : (nd);                   \
    (*(volatile u32 *)CACHE_THROUGH(&visu_fz_sj))++;                    \
    if ((jk) != (k ? 0u : 1u))          /* job_kind not the job's a */  \
        (*(volatile u32 *)CACHE_THROUGH(&visu_fz_jkc[k]))++;            \
} while (0)
#endif
#endif

#define DATA_VISUTAN  54        /* AVISTAN.INC (tools/make_data.py) */
#define DATA_VISUDIV  55        /* AFILLDIV.INC */

volatile u8 *visu_fb;

/* ADATA.ASM: projection (set by visu_init / visu_window / cameraangle) */
static s32 projclipx[2], projclipy[2], projclipz[2];
static s32 projmulx, projmuly, projaddx, projaddy;
static u16 projaspect;
static const u16 *avistan;

/* fill units: rows 8u..8u+7 (2026-12-08 hardware p18diag: 8-row units
 * filled in 17% less time than 4-row ones) */
#define UNIT_SH   3
#define UNIT_ROWS (1 << UNIT_SH)
#define UNITS     (200 >> UNIT_SH)
#define NOLINK    0xFFFF

/* One SH2's drawing state (both SH2s draw objects, sh/visu.c below):
 * rotated vertices, normals, projected vertices of the object being drawn
 * (VISU.C: o->v, o->n, o->pv; used only inside vis_drawobject), poly1 /
 * poly2, the clip counters, and its polygon list with the per-unit chains
 * (head / tail: word offsets from l0 of the unit's first / last record;
 * oh / ot the same for the object being drawn). */
typedef struct {
    v_vlist *vrot;              /* VISU_MAXV */
    v_nlist *nrot;              /* VISU_MAXN */
    v_pvlist *pvv;              /* VISU_MAXV */
    u16 *polys;                 /* POLYS_N */
    int clipcount;
    u16 clipvisfl;              /* ADRAWCLP.ASM:22, never cleared */
    u16 *l0, *lp, *lend;
    int seq;                    /* the master alone: flush when full */
    int ovf;                    /* the list was full: the frame again, seq */
#ifdef U2_FREEZE
    u32 fz_rec, fz_d0;          /* records added, VDIV by 0 (this frame) */
#endif
    v_object *const *j_obj;     /* U2_JOB_ARG: the objects job's table */
    void *uw;                   /* unit_work: this SH2's fill tables */
    int omin, omax;
    u32 xf, nobj;               /* PART_PROF */
    u32 g_hl, g_clip, g_add;    /* U2_DIAG: FRT ticks */
    u16 head[UNITS], tail[UNITS], oh[UNITS], ot[UNITS];
} vctx;
static vctx *ctx[2];

/* The object and fill code (section .u2_hot) runs from the end of
 * part_work: sh/sh.ld links it there (.u2_ovl) and stores it in ROM,
 * visu_init copies it. HOTF: may be inlined, HOT: a function of its own. */
#if defined(__sh__) || defined(__SH2__)
#define HOTF __attribute__((section(".u2_hot")))
#define HOT  __attribute__((section(".u2_hot"), noinline, used))
/* the fill's functions, together (sh/sh.ld: __u2_fill_start..end) */
#define HOTFILL __attribute__((section(".u2_hot.fill"), noinline, used))
extern u32 _u2_ovl_start[], _u2_ovl_end[], _u2_ovl_load[];
extern u8 _u2_fill_start[], _u2_fill_end[];
/* 32 / 32 by the SH7604 division unit (sh/hw.h hw_div): the same
 * quotient as C's / (toward zero), not libgcc's __sdivsi3 */
#define VDIV(n, d)  hw_div((s32)(n), (s32)(d))
#else
#define HOTF
#define HOT  __attribute__((noinline))
#define HOTFILL __attribute__((noinline))
#define VDIV(n, d)  ((s32)(n) / (s32)(d))
#endif

/* SH7604 division unit, 64 / 32 signed (DVSR, DVDNTH, DVDNTL: writing
 * DVDNTL starts it, DVDNTL is the quotient). The master's interrupts do
 * not use the unit. */
static inline s32 div64(s64 n, s32 d)
{
    *(volatile s32 *)0xFFFFFF00 = d;
    *(volatile s32 *)0xFFFFFF10 = (s32)(n >> 32);
    *(volatile s32 *)0xFFFFFF14 = (s32)n;
    return *(volatile s32 *)0xFFFFFF14;
}

#ifdef U2_FREEZE
#define FZ_D0(x, d) do { if (!(d)) (x)->fz_d0++; } while (0)
#else
#define FZ_D0(x, d) do { } while (0)
#endif

static inline u16 be16(const u8 *p) { return (u16)(p[0] << 8 | p[1]); }

/* ---------------- VISU.C ---------------- */

void visu_loadobject(v_object *o, const u8 *d)
{
    o->flags = F_DEFAULT;
    o->vnum = 0;
    o->nnum = 0;
    o->v0 = 0;
    o->n0 = 0;
    o->plnum = 1;
    o->name = "";
    for (;;) {
        const u8 *d0 = d;
        u32 l = (u32)d0[4] << 24 | (u32)d0[5] << 16 | (u32)d0[6] << 8 | d0[7];
        d = d0 + 8;
        if (d0[0] == 'E' && d0[1] == 'N' && d0[2] == 'D' && d0[3] == ' ')
            break;
        if (d0[0] == 'N' && d0[1] == 'A' && d0[2] == 'M' && d0[3] == 'E')
            o->name = (const char *)d;
        else if (d0[0] == 'V' && d0[1] == 'E' && d0[2] == 'R' && d0[3] == 'T') {
            o->vnum = be16(d);
            o->v0 = (const v_vlist *)(d + 4);
        } else if (d0[0] == 'N' && d0[1] == 'O' && d0[2] == 'R' && d0[3] == 'M') {
            o->nnum = be16(d);
            o->nnum1 = be16(d + 2);
            o->n0 = (const v_nlist *)(d + 4);
        } else if (d0[0] == 'P' && d0[1] == 'O' && d0[2] == 'L' && d0[3] == 'Y')
            o->pd = d;
        else if (d0[0] == 'O' && d0[1] == 'R' && d0[2] == 'D') {
            if (d0[3] == '0')
                o->pl[0] = (const u16 *)d;
            else if (d0[3] == 'E')
                o->pl[o->plnum++] = (const u16 *)d;
        }
        d = d0 + l + 8;
    }
}

static void calc_rotate(int count, v_vlist *dest, const v_vlist *src, const v_rmatrix *r);
static void calc_nrotate(int count, v_nlist *dest, const v_nlist *src, const v_rmatrix *r);
static u16 calc_project(int count, v_pvlist *dest, const v_vlist *src);
static void draw_polylist(vctx *x, const u16 *l, const u8 *d, int f);

static HOTF void drawobject(vctx *x, v_object *o)
{
    if (!(o->flags & F_VISIBLE))
        return;
#ifdef PART_PROF
    u32 t0 = frt_read();
    x->nobj++;
#endif
    v_vlist *vrot = x->vrot;
    calc_rotate(o->vnum, vrot, o->v0, o->r);
    if (o->flags & F_GOURAUD)
        calc_nrotate(o->nnum, x->nrot, o->n0, o->r);
    else
        calc_nrotate(o->nnum1, x->nrot, o->n0, o->r);
    u16 vf = calc_project(o->vnum, x->pvv, vrot);
#ifdef PART_PROF
    x->xf += (u16)(frt_read() - t0);   /* one object: < 91 ms */
#endif
    if (vf)
        return;                         /* object was completely out of screen */
    int a = 0;
    s32 al = 0x7fffffff;
    for (int b = 1; b < o->plnum; b++) {
        s32 bl = vrot[o->pl[b][1]].z;
        if (bl < al) {
            al = bl;
            a = b;
        }
    }
    draw_polylist(x, o->pl[a], o->pd, o->flags);
}

/* ---------------- ACALC.ASM ---------------- */

/* _calc_rotate (:512-578): the matrix entries' low words (movsx word),
 * 64-bit sums, >> unitshr, + the position; the normal index copied */
static HOTF void calc_rotate(int count, v_vlist *dest, const v_vlist *src, const v_rmatrix *r)
{
    s32 m0 = (s16)r->m[0], m1 = (s16)r->m[1], m2 = (s16)r->m[2];
    s32 m3 = (s16)r->m[3], m4 = (s16)r->m[4], m5 = (s16)r->m[5];
    s32 m6 = (s16)r->m[6], m7 = (s16)r->m[7], m8 = (s16)r->m[8];
    for (int i = 0; i < count; i++) {
        s32 x = src[i].x, y = src[i].y, z = src[i].z;
        dest[i].x = (s32)(((s64)m0 * x + (s64)m1 * y + (s64)m2 * z) >> 14) + r->x;
        dest[i].y = (s32)(((s64)m3 * x + (s64)m4 * y + (s64)m5 * z) >> 14) + r->y;
        dest[i].z = (s32)(((s64)m6 * x + (s64)m7 * y + (s64)m8 * z) >> 14) + r->z;
        dest[i].normal = src[i].normal;
    }
}

/* _calc_nrotate (:621-681): 16 x 16 products, a 32-bit sum (add / adc of
 * the halves), shrd bx,cx,14: bits 14..29 */
static HOTF void calc_nrotate(int count, v_nlist *dest, const v_nlist *src, const v_rmatrix *r)
{
    s32 m0 = (s16)r->m[0], m1 = (s16)r->m[1], m2 = (s16)r->m[2];
    s32 m3 = (s16)r->m[3], m4 = (s16)r->m[4], m5 = (s16)r->m[5];
    s32 m6 = (s16)r->m[6], m7 = (s16)r->m[7], m8 = (s16)r->m[8];
    for (int i = 0; i < count; i++) {
        s32 x = src[i].x, y = src[i].y, z = src[i].z;
        dest[i].x = (s16)(((u32)(m0 * x) + (u32)(m1 * y) + (u32)(m2 * z)) >> 14);
        dest[i].y = (s16)(((u32)(m3 * x) + (u32)(m4 * y) + (u32)(m5 * z)) >> 14);
        dest[i].z = (s16)(((u32)(m6 * x) + (u32)(m7 * y) + (u32)(m8 * z)) >> 14);
    }
}

/* _calc_singlez (:585-612): full 32-bit m[6..8], 64-bit sum, + z */
s32 visu_singlez(int vertex, const v_vlist *v, const v_rmatrix *r)
{
    const v_vlist *p = &v[vertex];
    return (s32)(((s64)r->m[6] * p->x + (s64)r->m[7] * p->y + (s64)r->m[8] * p->z) >> 14) + r->z;
}

/* _calc_applyrmatrix (:388-413): mulmatrices2 (:107-143, dest = apply *
 * dest: 32-bit products, 32-bit sums, sar 14), rotatesingle (:415-468,
 * the position by apply: 64-bit sums), + apply's position */
void visu_applyrmatrix(v_rmatrix *dest, const v_rmatrix *apply)
{
    const s32 *a = apply->m;
    s32 *d = dest->m, t[9];
    for (int row = 0; row < 3; row++)
        for (int col = 0; col < 3; col++)
            t[row * 3 + col] = (s32)((u32)a[row * 3] * (u32)d[col] +
                                     (u32)a[row * 3 + 1] * (u32)d[3 + col] +
                                     (u32)a[row * 3 + 2] * (u32)d[6 + col]) >> 14;
    for (int i = 0; i < 9; i++)
        d[i] = t[i];
    s32 x = dest->x, y = dest->y, z = dest->z;
    dest->x = (s32)(((s64)x * a[0] + (s64)y * a[1] + (s64)z * a[2]) >> 14);
    dest->y = (s32)(((s64)x * a[3] + (s64)y * a[4] + (s64)z * a[5]) >> 14);
    dest->z = (s32)(((s64)x * a[6] + (s64)y * a[7] + (s64)z * a[8]) >> 14);
    dest->x += apply->x;
    dest->y += apply->y;
    dest->z += apply->z;
}

/* _calc_project (:759-817): z below clipz[0]: VF_NEAR and z = clipz[0];
 * above clipz[1]: VF_FAR; y = Y muly / z + addy, x = mulx X / z + addx
 * (64-bit products, idiv); flags by 32-bit compares, 16 bits stored.
 * Returns the AND of the flags (0xffff when count is 0). */
static HOTF u16 calc_project(int count, v_pvlist *dest, const v_vlist *src)
{
    u16 and_ = 0xffff;
    for (int i = 0; i < count; i++) {
        s32 x = src[i].x, y = src[i].y, z = src[i].z;
        u16 vf = 0;
        if (z < projclipz[0]) {
            vf |= VF_NEAR;
            z = projclipz[0];
        } else if (z > projclipz[1])
            vf |= VF_FAR;
        s32 py = div64((s64)y * projmuly, z) + projaddy;
        if (py > projclipy[1]) vf |= VF_DOWN;
        if (py < projclipy[0]) vf |= VF_UP;
        dest[i].y = (s16)py;
        s32 px = div64((s64)projmulx * x, z) + projaddx;
        if (px > projclipx[1]) vf |= VF_RIGHT;
        if (px < projclipx[0]) vf |= VF_LEFT;
        dest[i].x = (s16)px;
        dest[i].vf = vf;
        and_ &= vf;
    }
    return and_;
}

/* ---------------- AVID.ASM ---------------- */

/* _vid_window (:92-115) */
void visu_window(s32 x1, s32 x2, s32 y1, s32 y2, s32 z1, s32 z2)
{
    projclipx[0] = x1;
    projclipx[1] = x2;
    projaddx = (x1 + x2) >> 1;
    projclipy[0] = y1;
    projclipy[1] = y2;
    projaddy = (y1 + y2) >> 1;
    projclipz[0] = z1;
    projclipz[1] = z2;
}

/* _vid_cameraangle (:60-85): half screen width x tan of half the angle
 * (avistan, 3..90 degrees) >> 8, muly = mulx x projaspect >> 8 (mul:
 * unsigned) */
void visu_cameraangle(u16 a)
{
    u32 halfw = (u32)(projclipx[1] - projaddx);
    u16 bx = a >> 1;
    if (bx < 8 * 64)
        bx = 8 * 64;
    if (bx >= 16384)
        bx = 16383;
    u32 t = avistan[bx >> 6];
    projmulx = (s32)(u32)(((u64)halfw * t) >> 8);
    projmuly = (s32)(u32)(((u64)(u32)projmulx * projaspect) >> 8);
}

/* ---------------- ADRAW.ASM / ADRAWCLP.ASM ---------------- */

/* poly1 / poly2 as words (AD.INC): SIDES 0, COLOR 1, FLAGS 2, VXSEG 3,
 * X 8 + 2i, Y 9 + 2i, VX 40 + 2i, GR 72 + 2i; 104 words each. VX holds
 * the vertex number here (the original: its offset; read only by
 * clipnear). The slack after poly2 takes a 17th vertex's GR (a 12-sided
 * polygon cut by all 5 planes), as the original's bytes after poly2. */
#define PW        104
#define P_SIDES   0
#define P_COLOR   1
#define P_FLAGS   2
#define P_X(i)    (8 + 2 * (i))
#define P_Y(i)    (9 + 2 * (i))
#define P_VX(i)   (40 + 2 * (i))
#define P_GR(i)   (72 + 2 * (i))
#define POLYS_N   (2 * PW + 16)
#define POLY1     (&x->polys[0])
#define POLY2     (&x->polys[PW])

/* newlight (ADRAW.ASM:20) */
static const s16 newlight[3] = { 12118, 10603, 3030 };

/* normallight (:46-72): 16-bit products, a 32-bit sum, its high word
 * sar 2*14-7-16, + 128, 0..255 */
static HOTF int normallight(const v_nlist *n)
{
    u32 s = (u32)((s32)n->x * newlight[0]) + (u32)((s32)n->y * newlight[1]) +
            (u32)((s32)n->z * newlight[2]);
    int ax = ((s16)(s >> 16) >> 5) + 128;
    if (ax > 255) ax = 255;
    if (ax < 0) ax = 0;
    return ax;
}

/* calclight (:24-44): no shade flag: 1 (the clamp after @@nc) */
static HOTF int calclight(u16 flags, const v_nlist *n)
{
    int ax;
    u16 sh = flags & F_SHADE32;
    if (sh)
        ax = normallight(n) >> (6 - (sh >> 10));
    else
        ax = 0;
    if (ax <= 1) ax = 1;
    if (ax >= 30) ax = 30;
    return ax;
}

/* checkculling (:74-95): hidden when the 64-bit dot product >= 0 */
static HOTF int hidden(const v_nlist *n, const v_vlist *v)
{
    s64 s = (s64)n->x * v->x + (s64)n->y * v->y + (s64)n->z * v->z;
    return s >= 0;
}

/* -------- ADRAWCLP.ASM -------- */

/* NEWCLIPNEXT / ZCLIPGETVX's list step: 0 at the end of the list */
static inline int clip_next(vctx *x, int *si)
{
    int dx = x->clipcount - 1;
    if (dx < 1)
        return 0;
    x->clipcount = dx;
    if (dx > 1)
        (*si)++;
    else
        *si = 0;                        /* clipzero */
    return 1;
}

static inline void clip_head(vctx *x, const u16 *s, u16 *d)
{
    d[P_SIDES] = s[P_SIDES];
    d[P_COLOR] = s[P_COLOR];
    x->clipcount = (u16)(s[P_SIDES] + 1);
    d[P_FLAGS] = s[P_FLAGS];
    d[3] = s[3];
    d[P_X(-1)] = 0x7fff;                /* for CLIPADDVX */
}

/* newclipup / down / left / right (:300-482) in one: c = the clipped
 * coordinate's word (0: X, 1: Y), dir +1 keeps c >= lim (up, left),
 * -1 keeps c <= lim (down, right). NEWCLIPCALC (:36-93) with
 * newclip_grd (:24-34). */
static HOTF void clip_side(vctx *x, const u16 *s, u16 *d, int c, s16 lim, int dir, int grd)
{
    int o = c ^ 1;
    int si = 0, bx = 0, di = 0;
    clip_head(x, s, d);
#define CV(i)  ((s16)s[8 + 2 * (i) + c])
#define VIS(i) (dir * ((s32)CV(i) - lim))
    if (VIS(si) >= 0)
        goto L2;
L1:
    bx = si;
    if (!clip_next(x, &si))
        goto L0;
    if (VIS(si) <= 0)
        goto L1;
    goto CALC;
L2:
    {                                   /* NEWCLIPCOPY */
        u16 x = s[P_X(si)], y = s[P_Y(si)];
        if (!(d[P_X(di - 1)] == x && d[P_Y(di - 1)] == y)) {
            d[P_X(di)] = x;
            d[P_Y(di)] = y;
            d[P_GR(di)] = s[P_GR(si)];
            di++;
        }
    }
    bx = si;
    if (!clip_next(x, &si))
        goto L0;
    if (VIS(si) >= 0)
        goto L2;
    {
        /* this point hidden: clip, then to hidden */
        int back = 1;
        goto CALC2;
CALC:
        back = 0;
CALC2:;
        s16 dxo = (s16)s[8 + 2 * si + o], cx = CV(si);
        s16 axo = (s16)s[8 + 2 * bx + o], bxc = CV(bx);
        int flip = 0;
        if (!(cx < bxc)) {
            flip = 1;
            s16 t = cx; cx = bxc; bxc = t;
            t = axo; axo = dxo; dxo = t;
        }
        s16 o0 = dxo;
        s16 bp = (s16)(lim - cx);
        s16 diff = (s16)(axo - dxo);
        s16 den = (s16)(bxc - cx);
        s16 mult = 0;
        if (den) {
            FZ_D0(x, den);
            mult = (s16)VDIV((s32)bp * 16384, den);
        }
        s16 res = (s16)((u16)(((s32)diff * mult) >> 14) + (u16)o0);
        if (!((s16)d[8 + 2 * (di - 1) + o] == res && (s16)d[8 + 2 * (di - 1) + c] == lim)) {
            d[8 + 2 * di + o] = (u16)res;
            d[8 + 2 * di + c] = (u16)lim;
            if (grd) {                  /* newclip_grd */
                int a = si, b = bx;     /* si: from, bx: to */
                if (flip) { a = bx; b = si; }
                s16 g = (s16)(s[P_GR(b)] - s[P_GR(a)]);
                d[P_GR(di)] = (u16)((u16)(((s32)g * mult) >> 14) + s[P_GR(a)]);
            }
            di++;
        }
        if (back)
            goto L1;
        goto L2;
    }
L0:
    d[P_SIDES] = (u16)di;
#undef CV
#undef VIS
}

/* ZCLIPCLIP (:123-194): the farther vertex (ties: the first one, bp)
 * and the nearer cut at z = clip, projected with z = clip */
static HOTF u16 zclip(const v_vlist *vrot, int bpv, int bxv, s32 clip, s16 *ox, s16 *oy)
{
    const v_vlist *f = &vrot[bxv], *n = &vrot[bpv];
    if (!(f->z > n->z)) {
        const v_vlist *t = f; f = n; n = t;
    }
    s32 esi = f->z - n->z, edi = f->z - clip;
    s32 x = div64((s64)(s32)(n->x - f->x) * edi, esi) + f->x;
    s32 y = div64((s64)(s32)(n->y - f->y) * edi, esi) + f->y;
    u16 vf = 0;
    s32 py = div64((s64)y * projmuly, clip) + projaddy;
    if (py > projclipy[1]) vf |= VF_DOWN;
    if (py < projclipy[0]) vf |= VF_UP;
    s32 px = div64((s64)x * projmulx, clip) + projaddx;
    if (px > projclipx[1]) vf |= VF_RIGHT;
    if (px < projclipx[0]) vf |= VF_LEFT;
    *ox = (s16)px;
    *oy = (s16)py;
    return vf;
}

/* clipnear (:244-296) */
static HOTF u16 clipnear(vctx *xc, const u16 *s, u16 *d)
{
    vctx *x = xc;
    const v_vlist *vrot = x->vrot;
    s32 clip = projclipz[0];
    int si = 0, di = 0, bp, bx;
    s16 px, py;
    clip_head(x, s, d);
    bx = s[P_VX(0)];
    if (clip <= vrot[bx].z)
        goto L2;
L1:                                     /* last point hidden */
    bp = bx;
    if (!clip_next(x, &si))
        goto L0;
    bx = s[P_VX(si)];
    if (clip >= vrot[bx].z)
        goto L1;
    x->clipvisfl |= zclip(vrot, bp, bx, clip, &px, &py);
    goto ADDVX;
L2:                                     /* last point visible: ZCLIPADDVISVX */
    {
        u16 vx = s[P_X(si)], vy = s[P_Y(si)];
        if (!(d[P_X(di - 1)] == vx && d[P_Y(di - 1)] == vy)) {
            d[P_X(di)] = vx;
            d[P_Y(di)] = vy;
            d[P_GR(di)] = s[P_GR(si)];
            di++;
        }
    }
    bp = bx;
    if (!clip_next(x, &si))
        goto L0;
    bx = s[P_VX(si)];
    if (clip <= vrot[bx].z)
        goto L2;
    x->clipvisfl |= zclip(vrot, bp, bx, clip, &px, &py);
    {                                   /* ZCLIPADDVX, then to hidden */
        int back = 1;
        goto ADD;
ADDVX:
        back = 0;
ADD:
        if (!((s16)d[P_X(di - 1)] == px && (s16)d[P_Y(di - 1)] == py)) {
            d[P_X(di)] = (u16)px;
            d[P_Y(di)] = (u16)py;
            d[P_GR(di)] = d[P_GR(di - 1)];
            di++;
        }
        if (back)
            goto L1;
        goto L2;
    }
L0:
    d[P_SIDES] = (u16)di;
    return x->clipvisfl;
}

/* newclip (:484-551): returns the clipped list (poly1 or poly2) */
static HOTF u16 *newclip(vctx *x, u16 *si, u16 *di, u16 dx, u16 flags)
{
    int grd = (flags & F_GOURAUD) != 0;
    u8 dh = dx >> 8, dl = (u8)dx;
    u16 *t;
    if (dh & VF_FAR) {
        si[P_SIDES] = 0;
        return si;
    }
    if ((dl & VF_NEAR) && si[P_SIDES]) {
        u16 al = clipnear(x, si, di);
        t = si; si = di; di = t;
        dl |= (u8)al;
    }
    if ((dl & VF_UP) && si[P_SIDES]) {
        clip_side(x, si, di, 1, (s16)projclipy[0], 1, grd);
        t = si; si = di; di = t;
    }
    if ((dl & VF_DOWN) && si[P_SIDES]) {
        clip_side(x, si, di, 1, (s16)projclipy[1], -1, grd);
        t = si; si = di; di = t;
    }
    if ((dl & VF_LEFT) && si[P_SIDES]) {
        clip_side(x, si, di, 0, (s16)projclipx[0], 1, grd);
        t = si; si = di; di = t;
    }
    if ((dl & VF_RIGHT) && si[P_SIDES]) {
        clip_side(x, si, di, 0, (s16)projclipx[1], -1, grd);
        t = si; si = di; di = t;
    }
    return si;
}

/* ---------------- AVIDFILL.ASM + poly_nrm / poly_grd ----------------
 *
 * poly_nrm / poly_grd (ADRAW.ASM:150-410) write a stream of edges for
 * drawfill_nrm / drawfill_grd (AVIDFILL.ASM:76-523), which run it at
 * once (draw_polylist, :580-595). Here draw_polylist puts each clipped
 * polygon (its vertices' X, Y, GR) in a list; at the end of the frame
 * (or when the list is full) both SH2s fill the list's polygons in order,
 * each in the 8-row units it takes (sh/split.h). A unit walks a polygon's
 * edges as poly_nrm / poly_grd and the fill do, with the stream's values:
 * edge x as 16.16 (x << 16 | 0x8000, slope (x1 - x0) << 16 / h, idiv),
 * colour start / add (16 bits, add = diff / h, idiv), segment length
 * min(left, right), x (and colour) added before each row; it writes only
 * its own rows. The fill's edge state (vdf_*) is reloaded at each
 * polygon's start (both sides' first vertex is the top one), so it is
 * kept per polygon here.
 *
 * The unit code is in section .u2_hot with the object code (HOT, above). */

/* The fill's code must fit the SH2's 4 KB cache with room for its data:
 * each piece is one function, called from its places (2026-12-08
 * hardware p18diag: fill_unit with them inlined at every place was
 * about 9 KB, the row preparation took twice ares' time) */
#define HOTIN  static inline __attribute__((always_inline))

/* list record (u16): n, colour, gouraud, top vertex, top Y, bottom Y,
 * the next record's offset for each unit the rows top..bottom-1 reach
 * (NOLINK: the last), X[n], Y[n], GR[n] (gouraud only), the edge slopes
 * (list_add) */
#define R_HEAD   6

static const u16 *afd;                  /* afilldiv (in the work area) */
/* the job (written by the master before split_post) */
/* The slave takes the job's kind and object count from the job's a
 * (bit 0: 1 objects, 0 fill units; bits 1..: the object count) and the
 * object table from b. The other job values: each CPU reads them once at
 * the job's start, cache-through (JV), into its own unit_work (job_snap;
 * user instruction 2026-12-09: once a job, not at every use).
 * (2026-12-09 hardware, U2A over and over: about 1 s of frames drawn with
 * nothing in them, both buffers shown in turn; the diag build fzd: in
 * those frames the master did 1 fill unit and the slave none, no polygon
 * in the lists: the master saw the slave take the units, the slave did
 * not do them. With this (fzk) it did not come, the build before (fzd
 * 34acd7a) the same day: yes. User instruction 2026-12-09: in the normal
 * build. U2_NO_JOB_ARG: the old way, the static job_kind / job_nobj.) */
#ifndef U2_NO_JOB_ARG
#define U2_JOB_ARG
#endif
#ifdef U2_JOB_ARG
#define JV(v) (*(volatile __typeof__(v) *)CACHE_THROUGH(&(v)))
#else
#define JV(v) (v)
#endif
static const vctx *job_c[2];
static const u8 *job_bg;                /* the gaps: from this picture */
static u32 job_clear;                   /* or this colour + 1 (0: none) */
static u32 job_kind;                    /* 0 fill units, 1 objects */
static void (*unit_p)(u32 u, void *w);  /* w: the CPU's unit_work */

/* The fill of a unit (8 rows) goes near to far: the unit's polygons are
 * taken last first, and each row keeps the x ranges already drawn
 * (cov: sorted, apart). A polygon's row writes only the pixels left out
 * so far; at the end the pixels left get the background (U2A
 * vid_clearbg) or the clear colour (U2E vid_clear255). Each polygon's
 * row is one x range (flat: drawfill_nrm, gouraud: drawfill_grd writes
 * every pixel left..right once), so every pixel gets the value of the
 * last polygon over it, as the original's drawing in order over the
 * cleared screen. Too many polygons or ranges for the unit's tables: the
 * unit is done in order instead (background, then every polygon). */
#define COV_N  48               /* ranges a row */
#define RECS_N 256              /* polygons a unit */
typedef struct {
    s16 n, full;
    s16 s[COV_N], e[COV_N];
} cov_row;
typedef struct {
    const u16 *rec[RECS_N];
    cov_row cov[UNIT_ROWS];
    int ovf;
    int inorder;                /* every pixel, no ranges */
    u32 f_tot, f_wr;            /* U2_DIAG: FRT ticks of units, writes */
    u32 dg_inorder, dg_busy;    /* U2_FLASH: units done in order; in a unit */
    u32 dg_units;               /* U2_FREEZE: fill units done this frame */
    u32 fz_wr;                  /* U2_FREEZE: pixels written this frame */
    /* U2_JOB_ARG: the fill job's values, read once at its start */
    const u8 *j_bg;
    u32 j_clear;
    const vctx *j_c[2];
    volatile u8 *j_fb;
} unit_work;

#ifdef U2_JOB_ARG
static void job_snap(unit_work *w)
{
    w->j_bg = JV(job_bg);
    w->j_clear = JV(job_clear);
    w->j_c[0] = JV(job_c[0]);
    w->j_c[1] = JV(job_c[1]);
    w->j_fb = JV(visu_fb);
}
#define J_BG(w)    ((w)->j_bg)
#define J_CLEAR(w) ((w)->j_clear)
#define J_C(w, c)  ((w)->j_c[c])
#define J_FB(w)    ((w)->j_fb)
#else
#define J_BG(w)    job_bg
#define J_CLEAR(w) job_clear
#define J_C(w, c)  job_c[c]
#define J_FB(w)    visu_fb
#endif

/* flat span [a, b] (drawfill_nrm :121-176, a <= b): bytes to a 4-byte
 * boundary, then 32-bit words */
static HOTFILL void span_flat(volatile u8 *row, int a, int b, u8 c)
{
    volatile u8 *p = row + a, *e = row + b + 1;
    while (((u32)p & 3) && p < e)
        *p++ = c;
    u32 w = c * 0x01010101u;
    while (p + 4 <= e) {
        *(volatile u32 *)p = w;
        p += 4;
    }
    while (p < e)
        *p++ = c;
}

/* the background's bytes [a, b] of the row (U2A) */
HOTIN void span_copy(volatile u8 *row, const u8 *src, int a, int b)
{
    volatile u8 *p = row + a, *e = row + b + 1;
    const u8 *s = src + a;
    while (((u32)p & 3) && p < e)
        *p++ = *s++;
    while (p + 4 <= e) {
        *(volatile u32 *)p = *(const u32 *)s;
        p += 4;
        s += 4;
    }
    while (p < e)
        *p++ = *s++;
}

/* the pixels [xa, xb] of one gouraud row (drawfill_grd :240-522; l, r =
 * edge x, lc, rc colours): the right end pixel (right even), the left end
 * pixel (left odd) and the 2-pixel blocks between, each with the value
 * the original writes there; 1 pixel a write (2026-12-08 hardware, U2E
 * p18diag: 4 pixels a 32-bit write averaged 21730 against 18191) */
static HOTFILL void row_grd(volatile u8 *row, s16 l, s16 r, u16 lc, u16 rc, int xa, int xb)
{
    s16 ax = r, dx = l;
    u16 bx = lc, cx = rc;
    if (!(ax < dx)) {
        u16 t = bx; bx = cx; cx = t;
        s16 s = ax; ax = dx; dx = s;
    }
    dx--;
    u16 color1 = cx, color2 = bx;
    s16 left = ax, right = dx;
    if (!(right & 1) && right >= xa && right <= xb)
        row[right] = (u8)(color2 >> 8);
    if ((left & 1) && left >= xa && left <= xb)
        row[left] = (u8)(color1 >> 8);
    u16 lefts = (u16)(left + 1) >> 1;
    u16 dxr = (u16)(right - 1) >> 1;
    s16 blocks = (s16)(dxr - lefts + 1);
    if (blocks <= 0)
        return;
    u16 diff = (u16)(color1 - color2);
    s16 adder;
    if ((s16)diff >= 0)
        adder = (s16)(u16)(((u32)diff * afd[blocks]) >> 16);
    else {
        u16 t = (u16)(((u32)(u16)-diff * afd[blocks]) >> 16);
        adder = (s16)(u16)-t;
    }
    int x0 = 2 * lefts, k = 2 * blocks;
    int j0 = xa - x0, j1 = xb - x0;
    if (j0 < 0) j0 = 0;
    if (j1 > k - 1) j1 = k - 1;
    if (j0 > j1)
        return;
    volatile u8 *p = row + x0;
    if (adder >= 128 || adder <= -128) {
        if (adder >= 400 || adder <= -400) {
            /* gouraud1 (:333-389): 1 pixel steps of adder / 2; pixel
             * x0 + j: color2 + (k - 1 - j) d */
            s16 d = adder >> 1;
            u16 v = (u16)(color2 + (u16)((k - 1 - j0) * d));
            for (int j = j0; j <= j1; j++) {
                p[j] = (u8)(v >> 8);
                v = (u16)(v - d);
            }
            return;
        }
    } else if (blocks >= 4) {
        /* gouraud4 (:450-512): 4 pixel steps of adder * 2; the list
         * starts one step before color2 and has blocks / 2 + 1 values
         * (value g: color2 - d4 + (m - 1 - g) d4), pixel x0 + j has
         * value (j + sh) >> 2 */
        s16 d4 = (s16)(adder << 1);
        int m = (blocks >> 1) + 1;
        int sh = (lefts & 1) ? 2 : 0;
        int g = (j0 + sh) >> 2;
        u16 v = (u16)(color2 - d4 + (u16)((m - 1 - g) * d4));
        for (int j = j0; j <= j1; j++) {
            if (j > j0 && !((j + sh) & 3))
                v = (u16)(v - d4);
            p[j] = (u8)(v >> 8);
        }
        return;
    }
    /* gouraud2 (:393-446): 2 pixel steps of adder; pixels x0 + 2b, + 1:
     * color2 + (blocks - 1 - b) adder */
    u16 v = (u16)(color2 + (u16)((blocks - 1 - (j0 >> 1)) * adder));
    for (int j = j0; j <= j1; j++) {
        p[j] = (u8)(v >> 8);
        if (j & 1)
            v = (u16)(v - adder);
    }
}

/* one row's span [a, b] (0..319) of a polygon: its pixels not drawn yet
 * (cv: 0, all), then the span joins the drawn ranges; 0 when the table
 * is full (w->ovf) */
#define WT0 do { } while (0)
#define WT1 do { } while (0)
#ifdef U2_FREEZE
#define FZ_WR(w, n) ((w)->fz_wr += (u32)(n))
#else
#define FZ_WR(w, n) do { } while (0)
#endif
#define SPAN_OUT(xa, xb) do { \
    FZ_WR(w, (xb) - (xa) + 1); \
    WT0; \
    if (grd) \
        row_grd(row, l, rr, lcv, rcv, (xa), (xb)); \
    else \
        span_flat(row, (xa), (xb), color); \
    WT1; \
} while (0)

/* A polygon's edge walk (poly_nrm / poly_grd's side reloads, above): the
 * two sides' x (16.16) and colour sums for the rows before cury, their
 * adds, the rows left on each side's edge, the sides' lower vertices */
typedef struct {
    s32 lx, la, rx, ra;
    u16 lc, lca, rc, rca;
    s16 lhig, rhig, cury;
    int si, di;
} edge_st;

/* a record's arrays (list_add's layout) */
typedef struct {
    int n, grd;
    const s16 *X, *Y;
    const u16 *GR, *SX;
    const s16 *SG;
} rec_v;

HOTIN int rec_units(const u16 *r)
{
    return (((s16)r[5] - 1) >> UNIT_SH) - ((s16)r[4] >> UNIT_SH) + 1;
}

HOTIN void rec_view(const u16 *r, rec_v *v)
{
    int n = r[0], nu = rec_units(r);
    v->n = n;
    v->grd = r[2];
    v->X = (const s16 *)r + R_HEAD + nu;
    v->Y = v->X + n;
    v->GR = (const u16 *)(v->Y + n);
    v->SX = v->GR + (v->grd ? n : 0);
    v->SG = (const s16 *)v->SX + 2 * n;
}

/* the walk at the polygon's top vertex (the first reloads come next) */
HOTIN void edge_top(edge_st *e, const u16 *r)
{
    e->si = e->di = r[3];
    e->cury = (s16)r[4];
    e->lhig = e->rhig = 0;
    e->lx = e->la = e->rx = e->ra = 0;
    e->lc = e->lca = e->rc = e->rca = 0;
}

/* the side reloads at cury, then the rows to the next reload (-1: the
 * polygon ends here) */
HOTIN int edge_seg(edge_st *e, const rec_v *v)
{
    const s16 *X = v->X, *Y = v->Y;
    int omax = v->n - 1;
    if (Y[e->si] == e->cury) {          /* left side reload */
        int si = e->si, b;
        u16 h;
        for (;;) {
            b = si - 1;
            if (b < 0) b = omax;
            if ((u16)Y[b] < (u16)Y[si])
                return -1;              /* turned upwards: end */
            h = (u16)(Y[b] - Y[si]);
            if (h)
                break;
            si = b;
        }
        e->lhig = (s16)h;
        if (v->grd) {
            e->lc = v->GR[si];
            e->lca = (u16)v->SG[b];     /* edge b: b .. si */
        }
        e->lx = (s32)((u32)X[si] << 16 | 0x8000);
        e->la = (s32)((u32)v->SX[2 * b] << 16 | v->SX[2 * b + 1]);
        e->si = b;
    }
    if (Y[e->di] == e->cury) {          /* right side reload */
        int di = e->di, b;
        u16 h;
        for (;;) {
            b = di + 1;
            if (b > omax) b = 0;
            if ((u16)Y[b] < (u16)Y[di])
                return -1;
            h = (u16)(Y[b] - Y[di]);
            if (h)
                break;
            di = b;
        }
        e->rhig = (s16)h;
        if (v->grd) {
            e->rc = v->GR[di];
            e->rca = (u16)v->SG[di];    /* edge di: di .. b */
        }
        e->rx = (s32)((u32)X[di] << 16 | 0x8000);
        e->ra = (s32)((u32)v->SX[2 * di] << 16 | v->SX[2 * di + 1]);
        e->di = b;
    }
    return e->lhig < e->rhig ? e->lhig : e->rhig;
}

/* k rows of the walk without drawing (k <= the segment's rows) */
HOTIN void edge_skip(edge_st *e, int k)
{
    e->lx += (s32)((u32)e->la * (u32)k);
    e->rx += (s32)((u32)e->ra * (u32)k);
    e->lc = (u16)(e->lc + e->lca * k);
    e->rc = (u16)(e->rc + e->rca * k);
    e->lhig -= k;
    e->rhig -= k;
    e->cury += k;
}

/* one polygon (record r), rows b0..b1-1 only; w: the unit's ranges
 * (w->inorder: every pixel) */
static HOTFILL void fill_poly(const u16 *r, int b0, int b1, unit_work *w)
{
    rec_v v;
    rec_view(r, &v);
    int grd = v.grd;
    u8 color = (u8)r[1];
    edge_st e;
    edge_top(&e, r);
    for (;;) {
        int y = e.cury;
        if (y >= b1)
            return;
        int cnt = edge_seg(&e, &v);
        if (cnt < 0)
            return;
        if (y + cnt <= b0) {            /* above the unit: the same sums */
            edge_skip(&e, cnt);
            continue;
        }
        if (y < b0) {
            edge_skip(&e, b0 - y);
            cnt -= b0 - y;
            y = b0;
        }
        e.lhig -= cnt;                  /* the segment's rest */
        e.rhig -= cnt;
        e.cury += cnt;
        s32 lx = e.lx, la = e.la, rx = e.rx, ra = e.ra;
        u16 lc = e.lc, lca = e.lca, rc = e.rc, rca = e.rca;
        volatile u8 *row = J_FB(w) + (s32)y * 320;
        for (; cnt > 0; cnt--, y++, row += 320) {
            if (y >= b1)
                return;
            lx += la;
            rx += ra;
            lc += lca;
            rc += rca;
            s16 l = (s16)(lx >> 16), rr = (s16)(rx >> 16);
            u16 lcv = lc, rcv = rc;
            if (l == rr)
                continue;
            int a = rr < l ? rr : l, b = (rr < l ? l : rr) - 1;
            if (a < 0) a = 0;
            if (b > 319) b = 319;
            if (a > b)
                continue;
            if (w->inorder) {
                SPAN_OUT(a, b);
                continue;
            }
            cov_row *cv = &w->cov[y - b0];
            if (cv->full)
                continue;
            /* the drawn ranges up to a, the gaps in [a, b], the merge */
            int cn = cv->n, i = 0;
            s16 *S = cv->s, *E = cv->e;
            while (i < cn && E[i] < a - 1)
                i++;
            int j = i, xx = a;
            while (j < cn && S[j] <= b + 1) {
                if (S[j] > xx && xx <= b)
                    SPAN_OUT(xx, S[j] - 1 > b ? b : S[j] - 1);
                if (E[j] + 1 > xx)
                    xx = E[j] + 1;
                j++;
            }
            if (xx <= b)
                SPAN_OUT(xx, b);
            /* ranges i..j-1 touch or overlap [a, b]: one range */
            int ns = a, ne = b;
            if (j > i) {
                if (S[i] < ns) ns = S[i];
                if (E[j - 1] > ne) ne = E[j - 1];
            }
            int d = 1 - (j - i);        /* change of the count */
            if (cn + d > COV_N) {
                w->ovf = 1;
                return;
            }
            if (d > 0)
                for (int t = cn - 1; t >= j; t--) {
                    S[t + 1] = S[t];
                    E[t + 1] = E[t];
                }
            else if (d < 0)
                for (int t = j; t < cn; t++) {
                    S[t + d] = S[t];
                    E[t + d] = E[t];
                }
            S[i] = (s16)ns;
            E[i] = (s16)ne;
            cv->n = (s16)(cn + d);
            if (cv->n == 1 && ns == 0 && ne == 319)
                cv->full = 1;
        }
        e.lx = lx;
        e.rx = rx;
        e.lc = lc;
        e.rc = rc;
    }
}
#undef SPAN_OUT

/* the pixels left of row y (none drawn: all) from the background or the
 * clear colour */
static HOTFILL void gaps_row(volatile u8 *row, int y, const cov_row *cv, unit_work *w)
{
    int xx = 0;
    (void)w;
    for (int i = 0; i <= (cv ? cv->n : 0); i++) {
        int s = cv && i < cv->n ? cv->s[i] : 320;
        if (s > xx) {
            FZ_WR(w, s - xx);
            if (J_BG(w))
                span_copy(row, J_BG(w) + y * 320, xx, s - 1);
            else
                span_flat(row, xx, s - 1, (u8)(J_CLEAR(w) - 1));
        }
        if (cv && i < cv->n)
            xx = cv->e[i] + 1;
    }
}

/* unit u: rows 8u..8u+7 by the SH2 cpu (0 master, 1 slave): the
 * polygons of both lists that reach the unit (the master's list, then
 * the slave's: the original's order), drawn last first */
static HOTFILL void fill_unit(u32 u, void *wv)
{
    int b0 = u * UNIT_ROWS, b1 = b0 + UNIT_ROWS;
    unit_work *w = (unit_work *)wv;
    int gaps = J_BG(w) || J_CLEAR(w);
#ifdef U2_DIAG
    u16 tu = frt_read();
#endif
    int nr = 0;
    w->ovf = 0;
    w->inorder = 0;
    for (int c = 0; c < 2; c++) {
        const vctx *x = J_C(w, c);
        if (!x)
            continue;
        const u16 *l0 = x->l0;
        for (u32 o = x->head[u]; o != NOLINK; ) {
            const u16 *r = l0 + o;
            if (nr < RECS_N)
                w->rec[nr] = r;
            nr++;
            o = r[R_HEAD + u - ((s16)r[4] >> UNIT_SH)];
        }
    }
    if (nr <= RECS_N) {
        for (int i = 0; i < UNIT_ROWS; i++)
            w->cov[i].n = w->cov[i].full = 0;
        int full = 0;
        for (int k = nr - 1; k >= 0 && !w->ovf; k--) {
            fill_poly(w->rec[k], b0, b1, w);
            if (!(k & 7)) {             /* every row drawn: the rest hidden */
                full = 1;
                for (int i = 0; i < UNIT_ROWS; i++)
                    full &= w->cov[i].full;
                if (full)
                    break;
            }
        }
        if (!w->ovf) {
            if (gaps) {
                WT0;
                for (int i = 0; i < UNIT_ROWS; i++)
                    gaps_row(J_FB(w) + (b0 + i) * 320, b0 + i, &w->cov[i], w);
                WT1;
            }
#ifdef U2_DIAG
            w->f_tot += (u16)(frt_read() - tu);
#endif
            return;
        }
    }
    /* in order: the background, then every polygon */
    w->inorder = 1;
#ifdef U2_FLASH
    w->dg_inorder++;
#endif
    if (gaps) {
        WT0;
        for (int i = 0; i < UNIT_ROWS; i++)
            gaps_row(J_FB(w) + (b0 + i) * 320, b0 + i, 0, w);
        WT1;
    }
    for (int c = 0; c < 2; c++) {
        const vctx *x = J_C(w, c);
        if (!x)
            continue;
        const u16 *l0 = x->l0;
        for (u32 o = x->head[u]; o != NOLINK; ) {
            const u16 *r = l0 + o;
            fill_poly(r, b0, b1, w);
            o = r[R_HEAD + u - ((s16)r[4] >> UNIT_SH)];
        }
    }
#ifdef U2_DIAG
    w->f_tot += (u16)(frt_read() - tu);
#endif
}

static void ctx_reset(vctx *x)
{
    x->lp = x->l0;
    x->ovf = 0;
#ifdef U2_FREEZE
    x->fz_rec = x->fz_d0 = 0;
#endif
    for (int u = 0; u < UNITS; u++)
        x->head[u] = x->tail[u] = x->oh[u] = NOLINK;
    x->omin = UNITS;
    x->omax = -1;
}

/* the drawn object's chains to the list's: after (master), or before
 * (slave: it draws its objects last first) */
static HOTF void object_end(vctx *x, int before)
{
    u16 *l0 = x->l0;
    for (int u = x->omin; u <= x->omax; u++) {
        u32 h = x->oh[u];
        if (h == NOLINK)
            continue;
        u32 t = x->ot[u];
        if (!before) {
            if (x->head[u] == NOLINK)
                x->head[u] = (u16)h;
            else {
                u16 *r = l0 + x->tail[u];
                r[R_HEAD + u - ((s16)r[4] >> UNIT_SH)] = (u16)h;
            }
            x->tail[u] = (u16)t;
        } else {
            u16 *r = l0 + t;
            r[R_HEAD + u - ((s16)r[4] >> UNIT_SH)] = x->head[u];
            if (x->head[u] == NOLINK)
                x->tail[u] = (u16)t;
            x->head[u] = (u16)h;
        }
        x->oh[u] = NOLINK;
    }
    x->omin = UNITS;
    x->omax = -1;
}

#ifdef U2_DIAG
/* the lists' records, rows, area (shoelace, pixels), gouraud area */
u32 visu_diag_recs, visu_diag_rows, visu_diag_area, visu_diag_garea;
/* FRT ticks of both SH2s together: rotate / project, hidden / light,
 * clip, list (and the object's chains); fill: unit work but writes,
 * writes (spans, gouraud rows, gaps); where the code runs */
u32 visu_diag_g[4], visu_diag_f[2], visu_diag_fill_at, visu_diag_geo_at, visu_diag_fill_bytes;
static void diag_list(const vctx *x)
{
    for (const u16 *r = x->l0; r < x->lp; ) {
        int n = r[0], grd = r[2];
        int nu = (((s16)r[5] - 1) >> UNIT_SH) - ((s16)r[4] >> UNIT_SH) + 1;
        const s16 *X = (const s16 *)r + R_HEAD + nu, *Y = X + n;
        s32 a2 = 0;
        for (int i = 0; i < n; i++) {
            int j = i + 1 == n ? 0 : i + 1;
            a2 += (s32)X[i] * Y[j] - (s32)X[j] * Y[i];
        }
        if (a2 < 0) a2 = -a2;
        visu_diag_recs++;
        visu_diag_rows += (u32)((s16)r[5] - (s16)r[4]);
        visu_diag_area += (u32)a2 / 2;
        if (grd)
            visu_diag_garea += (u32)a2 / 2;
        r += R_HEAD + nu + n * (grd ? 3 : 2) + 2 * n + (grd ? n : 0);
    }
}
#endif

/* fill the lists of c0 (and c1) by both SH2s, then empty them */
static void fill_lists(vctx *c0, vctx *c1)
{
#ifdef U2_DIAG
    diag_list(c0);
    if (c1)
        diag_list(c1);
#endif
    job_c[0] = c0;
    job_c[1] = c1;
#ifdef PART_PROF
    u32 t0 = vbl_ticks32(0);
#endif
    job_kind = 0;
    unit_work *mw = (unit_work *)ctx[0]->uw;
#ifdef U2_JOB_ARG
    job_snap(mw);                       /* (the master's own values) */
#endif
    split_post(JOB_U2, 0, 0, UNITS);
    void (*f)(u32, void *) = unit_p;
    u32 w = SPLIT(0, 0, UNITS, f(u, mw), );
    SPLIT_REST(w, UNITS, f(u, mw));
#ifdef U2_FREEZE
    fz_job_master(1);
    visu_fz_rec = c0->fz_rec + (c1 ? c1->fz_rec : 0);
    visu_fz_d0 = c0->fz_d0 + (c1 ? c1->fz_d0 : 0);
#endif
#ifdef PART_PROF
    visu_prof_units += w < UNITS ? UNITS - SPLIT_NUM(SPLIT_CT(split_from)) : 0;
    visu_prof_fill += vbl_ticks32(0) - t0;
    u32 words = (u32)(c0->lp - c0->l0) + (c1 ? (u32)(c1->lp - c1->l0) : 0);
    if (words > visu_prof_words)
        visu_prof_words = words;
#endif
    ctx_reset(c0);
    if (c1)
        ctx_reset(c1);
    job_bg = 0;                         /* later fills: over these */
    job_clear = 0;
}

/* draw_polylist's fill call: the clipped polygon P into x's list */
static HOTF void list_add(vctx *x, const u16 *P)
{
#ifdef U2_FREEZE
    x->fz_rec++;
#endif
    int n = P[P_SIDES];
    int grd = (P[P_FLAGS] & F_GOURAUD) != 0;
    /* uppermost vertex (the first of the lowest Y), lowest Y (:162-179) */
    int bx = 0;
    s16 dx = (s16)P[P_Y(0)], bp = dx;
    for (int i = 1; i < n; i++) {
        s16 ax = (s16)P[P_Y(i)];
        if (ax > bp) bp = ax;
        if (ax < dx) {
            dx = ax;
            bx = i;
        }
    }
    if (dx == bp)
        return;                         /* height zero, nothing to do */
    int u0 = dx >> UNIT_SH, u1 = (bp - 1) >> UNIT_SH;
    int nu = u1 - u0 + 1;
    if (x->lp + R_HEAD + nu + 6 * n > x->lend) {
        if (!x->seq) {
            x->ovf = 1;                 /* the frame again by the master */
            return;
        }
        object_end(x, 0);
#ifdef U2_FLASH
        visu_dg_flush++;
#endif
        fill_lists(x, 0);
    }
    u16 *r = x->lp;
    u32 off = (u32)(r - x->l0);
    r[0] = (u16)n;
    r[1] = (u8)P[P_COLOR];
    r[2] = (u16)grd;
    r[3] = (u16)bx;
    r[4] = (u16)dx;
    r[5] = (u16)bp;
    u16 *q = r + R_HEAD;
    for (int u = u0; u <= u1; u++) {    /* this object's chains */
        *q++ = NOLINK;
        if (x->oh[u] == NOLINK)
            x->oh[u] = (u16)off;
        else {
            u16 *t = x->l0 + x->ot[u];
            t[R_HEAD + u - ((s16)t[4] >> UNIT_SH)] = (u16)off;
        }
        x->ot[u] = (u16)off;
    }
    if (u0 < x->omin) x->omin = u0;
    if (u1 > x->omax) x->omax = u1;
    for (int i = 0; i < n; i++) q[i] = P[P_X(i)];
    q += n;
    for (int i = 0; i < n; i++) q[i] = P[P_Y(i)];
    q += n;
    if (grd) {
        for (int i = 0; i < n; i++) q[i] = P[P_GR(i)];
        q += n;
    }
    /* each edge k (vertices k, k + 1) from its upper end down, as
     * poly_nrm / poly_grd compute it at a side's reload: x slope
     * (x1 - x0) << 16 / h (idiv), colour add (GR1 - GR0) / h (16 bits);
     * hi / lo words, then the colour adds */
    u16 *sg = q + 2 * n;
    for (int k = 0; k < n; k++) {
        int j = k + 1 == n ? 0 : k + 1;
        s16 yk = (s16)P[P_Y(k)], yj = (s16)P[P_Y(j)];
        int up = k, lo = j;
        if (yj < yk) { up = j; lo = k; }
        s16 h = (s16)(yk > yj ? yk - yj : yj - yk);
        s32 sl = 0;
        s16 g = 0;
        if (h) {
            FZ_D0(x, h);
            sl = VDIV(((u32)(s16)P[P_X(lo)] - (u32)(s16)P[P_X(up)]) << 16, h);
            if (grd) {
                FZ_D0(x, h);
                g = (s16)VDIV((s16)(P[P_GR(lo)] - P[P_GR(up)]), h);
            }
        }
        q[2 * k] = (u16)((u32)sl >> 16);
        q[2 * k + 1] = (u16)sl;
        if (grd)
            sg[k] = (u16)g;
    }
    x->lp = sg + (grd ? n : 0);
}

/* _draw_polylist (ADRAW.ASM:437-604), v / pv / n: x's vrot, pvv, nrot */
static HOTF void draw_polylist(vctx *x, const u16 *l, const u8 *d, int f)
{
    if (!(f & 1))
        return;
    const v_vlist *vrot = x->vrot;
    const v_nlist *nrot = x->nrot;
    const v_pvlist *pvv = x->pvv;
    u16 *p1 = POLY1;
#ifdef U2_DIAG
    /* U2_DIAG: each polygon's time to hidden / light, clip, list */
    u16 tq = frt_read();
#define DT(v) do { u16 t_ = frt_read(); x->v += (u16)(t_ - tq); tq = t_; } while (0)
#else
#define DT(v) do { } while (0)
#endif
    for (l += 2; *l; l++) {
        if (x->ovf)
            return;
        const u8 *s = d + *l;
        u16 hdr = (u16)(s[0] | s[1] << 8);      /* byte sides, byte flags */
        u16 fl = (u16)((f | 0x0f00) & hdr);
        p1[P_FLAGS] = fl;
        u16 sides = hdr & 0xff;
        p1[P_SIDES] = sides;
        if (s[2] == 0xff && s[3] == 0xff) {
            DT(g_hl);
            continue;                   /* color -1 */
        }
        const v_nlist *nn = &nrot[be16(s + 4)];
        if (!(fl & F_2SIDE) && hidden(nn, &vrot[be16(s + 6)])) {
            DT(g_hl);
            continue;
        }
        u8 col;
        if (!(fl & F_GOURAUD))
            col = (u8)(calclight(fl, nn) + s[2]);
        else
            col = s[2];
        p1[P_COLOR] = (p1[P_COLOR] & 0xff00) | col;
        u8 dh = 0xff, dl = 0;
        for (u16 i = 0; i < sides && i < 16; i++) {
            u16 vi = be16(s + 6 + 2 * i);
            p1[P_VX(i)] = vi;
            u8 vf = (u8)pvv[vi].vf;
            dh &= vf;
            dl |= vf;
            p1[P_X(i)] = (u16)pvv[vi].x;
            p1[P_Y(i)] = (u16)pvv[vi].y;
        }
        if (fl & F_GOURAUD)
            for (u16 i = 0; i < sides && i < 16; i++) {
                int q = calclight(fl, &nrot[vrot[p1[P_VX(i)]].normal]);
                p1[P_GR(i)] = (u16)((u8)(q + col) << 8);
            }
        DT(g_hl);
        if (dh)
            continue;                   /* entire polygon invisible */
        u16 *si = p1;
        if (dl) {
            si = newclip(x, p1, POLY2, (u16)(dh << 8 | dl), fl);
            DT(g_clip);
            if (!si[P_SIDES])
                continue;
        }
        list_add(x, si);
        DT(g_add);
    }
#undef DT
}

/* ---------------- the frame ----------------
 *
 * The objects (far to near) are shared by object between the SH2s
 * (JOB_U2 kind 1, sh/split.h): the master takes them from the first up,
 * the slave from the last down, so the master's list holds the first
 * objects and the slave's the rest, each object's polygons in their
 * order. Then both fill the units (kind 0) from the master's list, then
 * the slave's: every unit gets the polygons in the original's order.
 * Each SH2 has its own poly1 / poly2 and clipvisfl: the clipvisfl bits
 * only run more clip passes, which here pass every vertex (all inside)
 * and drop repeated points, which the fill does not see (an edge of
 * height 0 is skipped). A list that gets full: the frame again by the
 * master alone, filling whenever its list is full (as before). */

static v_object *const *job_obj;
static u32 job_nobj;

static HOTF void geo_unit(vctx *x, u32 u, int before)
{
#ifdef U2_JOB_ARG
    v_object *const *jo = x->j_obj;     /* the job's table (job's b) */
    drawobject(x, JV(jo[u]));           /* each object once a job */
#else
    drawobject(x, job_obj[u]);
#endif
#ifdef U2_DIAG
    u16 t0 = frt_read();
#endif
    object_end(x, before);
#ifdef U2_DIAG
    x->g_add += (u16)(frt_read() - t0);
#endif
}

RAMCODE void visu_slave(u32 kind, u32 a, const void *b, u32 seq)
{
    (void)kind; (void)a; (void)b;
    u32 tag = SPLIT_SLAVE_TAG(seq);
    cache_purge();                      /* what the master wrote */
#if defined(U2_FREEZE) && defined(U2_FZ_ENTRY)
    /* (2026-12-09 hardware: with this block at the job's entry, between
     * the purge and the job_kind read, the stop did not come in about
     * 100 minutes; with the job's values recorded only at its end it
     * came in round 2. Off by default.) */
    {
        u32 jc = job_kind;
        u32 jm = *(volatile u32 *)CACHE_THROUGH(&job_kind);
        int k = a ? 0 : 1;
        (*(volatile u32 *)CACHE_THROUGH(&visu_fz_sj))++;
        if (jc != a)
            (*(volatile u32 *)CACHE_THROUGH(&visu_fz_jkc[k]))++;
        if (jm != a)
            (*(volatile u32 *)CACHE_THROUGH(&visu_fz_jkm[k]))++;
    }
#endif
#ifdef U2_DIAG
    SH2_FRT_TCR = 0x01;                 /* the slave's FRT (sh/frt.h) */
#endif
#ifdef U2_JOB_ARG
    u32 jk = a & 1, nobj = a >> 1;
    vctx *x = JV(ctx[1]);               /* once a job; the rest: x, x->uw */
#else
    u32 jk = job_kind, nobj = job_nobj;
    vctx *x = ctx[1];
#endif
#ifdef U2_FREEZE
    u32 nd = 0;
    int k = (a & 1) ? 0 : 1;
#define FZ_ND nd++
#define FZ_FIN FZ_SREC(k, seq, tag, jk, nd)
#else
#define FZ_ND (void)0
#define FZ_FIN
#endif
    if (jk) {
#ifdef U2_JOB_ARG
        x->j_obj = (v_object *const *)b;
#endif
        SPLIT(1, tag, nobj, { FZ_ND; if (!x->ovf) geo_unit(x, u, 1); }, FZ_FIN);
    } else {
        unit_work *w = (unit_work *)x->uw;
#ifdef U2_JOB_ARG
        job_snap(w);
        void (*f)(u32, void *) = JV(unit_p);
#else
        void (*f)(u32, void *) = unit_p;
#endif
        SPLIT(1, tag, UNITS, { FZ_ND; f(u, w); }, FZ_FIN);
    }
#undef FZ_ND
#undef FZ_FIN
}

void visu_frame(const u8 *bg, int clear, u8 c, v_object *const *obj, u32 n)
{
    vctx *m = ctx[0], *s = ctx[1];
#ifdef U2_FREEZE
    for (int c = 0; c < 2; c++)
    {
        *(volatile u32 *)CACHE_THROUGH(&((unit_work *)ctx[c]->uw)->dg_units) = 0;
        *(volatile u32 *)CACHE_THROUGH(&((unit_work *)ctx[c]->uw)->fz_wr) = 0;
    }
#endif
    job_bg = bg;
    job_clear = clear ? (u32)c + 1 : 0;
#ifdef PART_PROF
    visu_prof_units = 0;
    visu_prof_fill = 0;
    visu_prof_clr = 0;
    m->xf = s->xf = 0;
    m->nobj = s->nobj = 0;
#ifdef U2_DIAG
    m->g_hl = m->g_clip = m->g_add = 0;
    s->g_hl = s->g_clip = s->g_add = 0;
    for (int c = 0; c < 2; c++) {
        unit_work *w = (unit_work *)ctx[c]->uw;
        w->f_tot = w->f_wr = 0;
    }
#endif
    u32 t0 = vbl_ticks32(0);
#endif
    m->seq = s->seq = 0;
    job_obj = obj;
    job_nobj = n;
    job_kind = 1;
    m->j_obj = obj;
#ifdef U2_JOB_ARG
    split_post(JOB_U2, 1 | n << 1, obj, n);
#else
    split_post(JOB_U2, 1, 0, n);
#endif
    u32 w = SPLIT(0, 0, n, if (!m->ovf) geo_unit(m, u, 0), );
    SPLIT_REST(w, n, if (!m->ovf) geo_unit(m, u, 0));
#ifdef U2_FREEZE
    fz_job_master(0);
#endif
    cache_purge();                      /* the slave's list */
#ifdef PART_PROF
    visu_prof_geo = vbl_ticks32(0) - t0;
    visu_prof_sobj = s->nobj;
    visu_prof_xf = m->xf;
#endif
#ifdef U2_DIAG
    visu_diag_g[0] = m->xf + s->xf;
    visu_diag_g[1] = m->g_hl + s->g_hl;
    visu_diag_g[2] = m->g_clip + s->g_clip;
    visu_diag_g[3] = m->g_add + s->g_add;
#endif
    if (m->ovf || s->ovf) {
#ifdef PART_PROF
        visu_prof_redo++;
#endif
#ifdef U2_FLASH
        visu_dg_redo++;
#endif
        ctx_reset(m);
        ctx_reset(s);
        m->seq = 1;
        for (u32 i = 0; i < n; i++)
            geo_unit(m, i, 0);
        fill_lists(m, 0);
    } else
        fill_lists(m, s);
#ifdef U2_DIAG
    visu_diag_f[0] = visu_diag_f[1] = 0;
    for (int c = 0; c < 2; c++) {
        unit_work *w = (unit_work *)ctx[c]->uw;
        u32 t = *(volatile u32 *)CACHE_THROUGH(&w->f_tot);
        u32 wr = *(volatile u32 *)CACHE_THROUGH(&w->f_wr);
        visu_diag_f[0] += t - wr;
        visu_diag_f[1] += wr;
    }
    visu_diag_fill_at = (u32)unit_p;
    visu_diag_geo_at = (u32)drawobject;
#if defined(__sh__) || defined(__SH2__)
    visu_diag_fill_bytes = (u32)(_u2_fill_end - _u2_fill_start);
#endif
#endif
}

#ifdef U2_FLASH
/* U2_FLASH: a unit with the slave's "in a unit" flag around it (the SH2
 * cache writes through: the master reads the flag past its cache) */
static HOTFILL void fill_unit_dg(u32 u, void *wv)
{
    unit_work *w = (unit_work *)wv;
    *(volatile u32 *)CACHE_THROUGH(&w->dg_busy) = 1;
    fill_unit(u, wv);
#ifdef U2_FREEZE
    (*(volatile u32 *)CACHE_THROUGH(&w->dg_units))++;
#endif
    *(volatile u32 *)CACHE_THROUGH(&w->dg_busy) = 0;
}

/* after visu_frame: the slave still in a unit (counted), the units done
 * in order by both SH2s so far */
/* (U2_LOOP: the units' counts start again at each visu_init; the total
 * so far is kept here, so the counts add up over the rounds) */
static u32 dg_inorder_base;
void visu_dg_sample(void)
{
    unit_work *s = (unit_work *)ctx[1]->uw, *m = (unit_work *)ctx[0]->uw;
    if (*(volatile u32 *)CACHE_THROUGH(&s->dg_busy))
        visu_dg_busy++;
    visu_dg_inorder = dg_inorder_base +
                      *(volatile u32 *)CACHE_THROUGH(&m->dg_inorder) +
                      *(volatile u32 *)CACHE_THROUGH(&s->dg_inorder);
#ifdef U2_FREEZE
    visu_fz_um = *(volatile u32 *)CACHE_THROUGH(&m->dg_units);
    visu_fz_us = *(volatile u32 *)CACHE_THROUGH(&s->dg_units);
    visu_fz_wr = *(volatile u32 *)CACHE_THROUGH(&m->fz_wr) +
                 *(volatile u32 *)CACHE_THROUGH(&s->fz_wr);
#endif
}
#endif

/* ---------------- init ---------------- */

/* one SH2's state and buffers at p (4-byte aligned), its list up to e */
static vctx *ctx_init(u8 *p, u8 *e)
{
    vctx *x = (vctx *)p;
    p += (sizeof(vctx) + 3) & ~3u;
    x->vrot = (v_vlist *)p;
    x->nrot = (v_nlist *)(x->vrot + VISU_MAXV);
    x->pvv = (v_pvlist *)(x->nrot + VISU_MAXN);
    x->polys = (u16 *)(x->pvv + VISU_MAXV);
    /* static state as a new EXE has it */
    for (u32 i = 0; i < POLYS_N; i++)
        x->polys[i] = 0;
    x->clipvisfl = 0;
    x->uw = x->polys + POLYS_N;
#ifdef U2_FLASH
    ((unit_work *)x->uw)->dg_inorder = ((unit_work *)x->uw)->dg_busy = 0;
#endif
    x->l0 = (u16 *)((u8 *)x->uw + ((sizeof(unit_work) + 3) & ~3u));
    x->lend = (u16 *)e;
    ctx_reset(x);
    return x;
}

void visu_init(void *work, u32 bytes, void *work2, u32 bytes2)
{
#ifdef U2_FLASH
    dg_inorder_base = visu_dg_inorder;  /* the total so far (0 at the part's load) */
#endif
    u16 *a = (u16 *)work;
    avistan = (const u16 *)demo_data(DATA_VISUTAN, 0);
    const u16 *fd = (const u16 *)demo_data(DATA_VISUDIV, 0);
    for (int i = 0; i < 512; i++)
        a[i] = fd[i];
    afd = a;
    u8 *rest = (u8 *)(a + 512);
#ifdef U2_FLASH
    unit_p = fill_unit_dg;
#else
    unit_p = fill_unit;
#endif
#if defined(__sh__) || defined(__SH2__)
    {                                   /* the code to where it is linked */
        u32 *d = _u2_ovl_start;
        const u32 *src = _u2_ovl_load;
        while (d < _u2_ovl_end)
            *d++ = *src++;
        cache_purge();
    }
#endif
    u8 *end = (u8 *)work + bytes;
    if (work2) {                        /* the slave's in its own area */
        ctx[0] = ctx_init(rest, end);
        ctx[1] = ctx_init((u8 *)work2, (u8 *)work2 + bytes2);
    } else {                            /* the rest in halves */
        u8 *mid = rest + (((u32)(end - rest) / 2) & ~3u);
        ctx[0] = ctx_init(rest, mid);
        ctx[1] = ctx_init(mid, end);
    }
    /* AVIDM1.ASM m1o_init / m11_init (:71-96, :44-69) */
    projclipz[0] = 256;
    projclipz[1] = 1000000000;
    projclipx[0] = 0;
    projclipx[1] = 319;
    projclipy[0] = 0;
    projclipy[1] = 199;
    projmulx = 250;
    projmuly = 220;
    projaddx = 160;
    projaddy = 100;
    projaspect = 225;
    job_bg = 0;
}
