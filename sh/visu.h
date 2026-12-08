/*
 * The VISU 3D library of U2A / U2E: reference/SecondReality/VISU (VISU.C,
 * ACALC.ASM, ADRAW.ASM, ADRAWCLP.ASM, AVIDFILL.ASM, AVID.ASM, AVIDM1.ASM;
 * data types CD.H / AD.INC). Transcribed routine by routine, with the
 * 386 code's word sizes (16-bit words, 32-bit / 64-bit sums where it uses
 * them), see sh/visu.c.
 */
#ifndef VISU_H
#define VISU_H

#include "hw.h"

typedef signed long long s64;
typedef unsigned long long u64;

/* CD.H */
#define VF_UP      1
#define VF_DOWN    2
#define VF_LEFT    4
#define VF_RIGHT   8
#define VF_NEAR    16
#define VF_FAR     32               /* AD.INC */

#define F_DEFAULT  0xf001
#define F_VISIBLE  0x0001
#define F_FLIP     0x0100
#define F_2SIDE    0x0200
#define F_SHADE8   0x0400
#define F_SHADE16  0x0800
#define F_SHADE32  0x0C00
#define F_GOURAUD  0x1000
#define F_TEXTURE  0x2000

typedef struct {                    /* CD.H s_rmatrix */
    s32 m[9];
    s32 x, y, z;
} v_rmatrix;

typedef struct {                    /* CD.H s_vlist (16 bytes) */
    s32 x, y, z;
    s16 normal, res;
} v_vlist;

typedef struct {                    /* CD.H s_nlist */
    s16 x, y, z, res;
} v_nlist;

typedef struct {                    /* CD.H s_pvlist without RESERVED */
    s16 x, y;
    u16 vf;
    u16 res;
} v_pvlist;

typedef struct {                    /* CD.H s_object (the fields used) */
    int flags;
    v_rmatrix *r0, *r;
    const u8 *pd;                   /* POLY chunk data (tools/make_data.py) */
    int plnum;
    const u16 *pl[16];
    int vnum, nnum, nnum1;
    int npoly;                      /* ORD0's polygons: the work estimate
                                       for sharing objects (visu_frame) */
    const v_vlist *v0;
    const v_nlist *n0;
    const char *name;
} v_object;

/* the most vertices / normals of one object in U2A and U2E (U2A.002: 285
 * vertices, U2E.028: 274 normals; tools/make_data.py visu_object) */
#define VISU_MAXV  320
#define VISU_MAXN  320

/* VISU.C vis_loadobject: the converted chunk file at d */
void visu_loadobject(v_object *o, const u8 *d);

/* ACALC.ASM */
void visu_applyrmatrix(v_rmatrix *dest, const v_rmatrix *apply);
s32  visu_singlez(int vertex, const v_vlist *v, const v_rmatrix *r);

/* AVID.ASM */
void visu_window(s32 x1, s32 x2, s32 y1, s32 y2, s32 z1, s32 z2);
void visu_cameraangle(u16 a);

/* AVIDM1.ASM m1o_init / m11_init (the projection values; no mode set),
 * and the library's static state as an EXE starts with it (ADATA.ASM,
 * ADRAW.ASM poly1 / poly2, ADRAWCLP.ASM clipvisfl, AVIDFILL.ASM) */
/* work: afilldiv, then each SH2's state, buffers and polygon list
 * (sh/visu.c vctx); with work2 the slave's are there, else the two share
 * the rest of work. Also copies the object and fill code to the last
 * VISU_OVL_BYTES of part_work (sh/sh.ld .u2_ovl): work must end before. */
void visu_init(void *work, u32 bytes, void *work2, u32 bytes2);
/* one SH2's state and buffers (without the list) */
#define VISU_CTX_BYTES (512 + 2048 + VISU_MAXV * 16 + VISU_MAXN * 8 + \
                        VISU_MAXV * 8 + (2 * 104 + 16) * 2)
/* the end of part_work the code runs from (the same value as sh/sh.ld) */
#define VISU_OVL_BYTES 0x3800
/* the least work area visu_init takes (4-byte aligned): afilldiv and
 * both SH2s' parts with 8 KB of list each */
#define VISU_WORK_MIN  (1024 + 2 * (VISU_CTX_BYTES + 8192))

/* a frame (VISU.C vis_drawobject for each of obj[0..n-1], far to near):
 * both SH2s draw the objects to polygon lists, then fill the lists
 * (sh/visu.c); bg: 320x200 copied first (U2A), or 0; clear: the screen
 * first set to colour c (U2E vid_clear255) */
void visu_frame(const u8 *bg, int clear, u8 c, v_object *const *obj, u32 n);
/* the slave's part (JOB_U2, sh/slave.c) */
void visu_slave(u32 kind, u32 a, const void *b, u32 seq);

/* where the fill writes: image line 0, 320 bytes a line (sh/video.h) */
extern volatile u8 *visu_fb;

#endif
