/*
 * TECHNO: two interference patterns (circles on circles) moving over each
 * other, a white flash and a wipe in four bands, then the bars: eleven
 * parallelograms XOR-filled into one bit plane a frame, the last 8 (doit3:
 * 4) frames' planes shown together; then the troll picture slides in and
 * ripples (the screen PANIC starts from). Original:
 * reference/SecondReality/TECHNO (KOE.C + KOEA.ASM + KOEB.ASM + POLYCLIP.ASM
 * = TECHNO.EXE, MAKEFILE). C++ version: Parts/TECHNO/KOE.cpp ("C++:").
 *
 * ---- The original ----
 *
 * KOE.C main:
 *   :119-168  pal[16][16]: colour a has the grey of popcount(a) (0..4),
 *             brightened by curpal c: r * (10 + c) / 10, g * (10 + c*7/9)
 *             / 10, b * (10 + c*5/9) / 10, at most 63
 *   :173-211  power0[b][c] = b == 15 ? c : (signed c) * b / 15
 *   :213-214  waits for dis_musplus() >= -4, dis_setmframe(0)
 *   :216      dointerference2 (KOEB.ASM): resetmode13 = waitb, palette 0,
 *             waitb, mode 0Dh (16 colours, 4 planes; overscan colour 255);
 *             init_interference: rows of 80 bytes (640 pixels); planes 0..2
 *             = _CIRCLE (3 planes of 320x200) and its mirror images to the
 *             right (bltlinerev, flip8) and below (rows 399 - y): a 640x400
 *             page. Then 256 frames: waitb; palanimc += patdir (-3; < 0 ->
 *             21); palfader += 2 (at most 512); colours 0..7 and 8..15 =
 *             mixpal(pal0[palanimc / 3 + 0..7], palfader) (<= 256: v * f
 *             >> 8, more: v + f - 256 up to 63: up to white). The window
 *             stays at (160, 100) (sizefade 0); the overlay is skipped (jmp
 *             @@OVER3).
 *   :218      initinterference (KOEA.ASM): the page again; plane 2 first
 *             holds _CIRCLE2 (1 plane, mirrored the same way), copied to 8
 *             buffers each 1 pixel to the right of the one before (rotate1:
 *             the 32000 bytes as one bit stream).
 *   :222      dointerference (KOEA.ASM:747-910), until mframe >= 925:
 *             waitb; pel pan = scrnposl; palanimc += patdir (0 until the
 *             music's row & 7 is 0 or 4, then -3); colours 0..7 = pal1
 *             (30,60,..,0 green * 8/9), 8..15 = pal2 (0,10,..,30, * 7/9) at
 *             palanimc; sinurot += 14; plane 3 of every row y = 44 bytes of
 *             the overlay page from bit 640 (overy + y) + overx + d - 7 on,
 *             d = power0[sinuspower][sin1024[(sinurot + 18 (y + 1)) / 2] >>
 *             3] (each row shifted); written at scrnpos (the window). MOVE:
 *             patdir; scrnrot += 5: scrnx / scrny = sin / 4 + (160, 100)
 *             (CRTC start: shown from the next waitb), overrot += 7: overx
 *             / overy; from frame 350 every 16th frame sinuspower++ (to 15).
 *   :224-228  flash(-1) (the palette now), flash(32 / 64 / 192 / 256): each
 *             a waitb and the 16 colours (p (256 - i) + 63 i) >> 8: white.
 *   :230-273  320x200 page 0 (40-byte rows) all colour 15; the flash's
 *             base = a * (6, 7, 8) / 2 (colour a)
 *   :275-315  waits for dis_musplus() >= -3, then for row & 7 == 7; four
 *             bands b (x b*80..+79): 21 frames: rows zly..zy-1 of the band
 *             to colour 0 (zya++, zy += zya), flash(a) (a 256..0, -32);
 *             then row & 7 == 7 again and flash to white.
 *   :327-330  doit1 (420 frames), doit2 (840), doit3 (980), each: one
 *             waitborder, then per frame: count -= waitborder (waitb;
 *             colours 0..15 = pal[curpal], curpal = 15 when the music's row
 *             changes to one with row & 7 == 7, then 1 less a frame); 11
 *             parallelograms (c = -10..10 by 2) from rot / vm (16-bit ints)
 *             through asmbox: clipanypoly (POLYCLIP.ASM: y, then x, the
 *             clipped points kept as they come) and drawline (XOR one bit
 *             per row, rows y1..y2-1, Bresenham from -(dy >> 1)) into a
 *             1-bit buffer; blit16: each row XOR-filled from the left into
 *             plane pl of page plv (8 KB pages); the CRTC shows page plv
 *             (all 4 planes) from the next waitb. plv++ (doit3: += 2) & 7,
 *             pl <<= 1 when plv is 0 again. doit3: 80-byte rows, the bars
 *             in the right half, the window at xpos (320: the bars, 0: the
 *             black left half): after mframe 2520 xpos = 0, then the end;
 *             when count < 333 xpos -= xposa / 4 (xposa++) until 0.
 *   :588-727  mode 13h, inittwk (320x400 unchained, palette 0), 160-byte
 *             rows (640 pixels): TROLL.UP in the right half; 4 waitbs (the
 *             loading), setpalarea (512 bytes: colours 0..169); waits for
 *             the music to pass order 35 row 48; the window from 0 to 320
 *             (xpos += xposa / 4, xposa++; count 300); 50 frames ripple:
 *             xpos = 320 + sin1024[ripple & 1023] / ripplep (ripplep * 5/4
 *             to 1024; ripple += ripplep + 100), the first 16 with the
 *             palette + 45 - 3c (palfade); then up to 420 frames until -6 <
 *             dis_musplus() < 16.
 *
 * ---- Here ----
 *
 * Frame buffer: rows of 324 bytes (S324) for everything up to doit3. A
 * window starting at pixel cx is drawn with its longs aligned to the data
 * (k = cx & 3 bytes first), the line table starts each row at byte k
 * (bit 0: the VDP's dot shift, MARS_VDP_SHIFT). The black line (outside
 * the 200 rows) is colour 255, as the original's overscan colour 255
 * (palette 0). TROLL: rows of 640 bytes, the picture in the right half
 * (400 lines -> 200 as the other 400-line pictures: tools/make_data.py
 * convert_picture_400), the window by the line table, colour 0 outside
 * (inittwk / mode 13h: overscan colour 0).
 *
 * Interference: the c3 page (320x200, colours 0..7) and the overlay as one
 * bit stream of 400 x 640 bits (tools/make_data.py techno_c3 / techno_ov)
 * are in part_work; each frame the window is drawn again (c3 | overlay
 * bit * 8), by both SH2s in units of 8 rows. The mirrored half of the page
 * is read backwards (byte-swapped longs). The display follows the
 * original's register timing: the window is the CRTC start latched at the
 * waitb (the last MOVE's), the overlay the one drawn after it, relative
 * to KOEA's own scrnpos. So the first KOEA frame shows the overlay only
 * where it was written (rows 100.., columns ..191 of the window: KOEA's
 * scrnpos is still 0), and the 4 flash frames show the last MOVE's window
 * with the overlay drawn for the one before. Plane 3 the original has
 * there from earlier frames (a strip of up to 8 columns / 2 rows) is 0
 * here.
 *
 * Bars: the parameters of each frame's 11 parallelograms are clipped as
 * the original does and kept (slots[page][plane], doit1 -> doit2 too, as
 * the pages are); each shown frame is drawn again from the 4 images of the
 * shown page: every edge toggles its plane's bit in a byte buffer (TU,
 * 8 rows x 320 per CPU), then each row is XOR-filled from the left (4
 * pixels a long) into the frame buffer: the colour number of the 4
 * planes. Units of 8 rows for both SH2s; doit_render lists each unit's
 * edges, a unit steps them from its first row (S(k) = (k xc - (dy >> 1))
 * / dy + 1 by a reciprocal) and reads only the longs between its leftmost
 * and rightmost toggle (doit_unit). doit3's window:
 * the bars drawn 320 - xpos pixels to the right.
 *
 * Time: one waitb a step (sh/demo.c 7 / 6 a VBlank); the code between two
 * waitbs runs in the call of the first. waitborder's frame count is 1 (one
 * frame a picture, as the original on a fast machine). mframe (KOEA's end,
 * doit3) is the music's tick count since the start (SHARED->s_tick_count,
 * as PLZPART: np_zframe, DIS/DISINT.ASM:412-425). Music waits: the plain
 * tests of the original ("reached or passed" by a position: row & 7 == 7
 * is the position (order, row | 7) reached; 35:48 passed); a wait that had
 * to wait lets the next step run in the same call (as BEGLOGO). The time
 * the original takes for its CPU-bound set-ups (init_interference,
 * loading TROLL.UP) is not added. Started as the first part (START_PART 6)
 * the first music wait is skipped (as JPLOGO).
 *
 * The inner loops (koe_unit, doit_unit) are in section .techno_hot (ROM,
 * sh/sh.ld) and copied into part_work at init: SDRAM has no room for more
 * RAMCODE (the master's stack, docs/HANDOFF.md). They call nothing.
 */
#include "hw.h"
#include "demo.h"
#include "video.h"
#include "work.h"
#include "job.h"
#include "split.h"
#include "shared.h"
#include "parts.h"
#ifdef PART_PROF
#include "frt.h"
#include "text.h"
#endif
#ifdef TECHNO_DIAG
/* diag build (-DPART_PROF -DTECHNO_DIAG): the bars' time split per CPU.
 * tdiag[cpu]: 0 edge stepping, 1 row fill (frame buffer), 2 units,
 * 3 slave: whole job; 4 slave: of it the mixer. Written through the
 * cache-through address (both CPUs). */
#include "mixer.h"
static u32 tdiag[2][10];  /* + 5 edge starts, 6 edge steps (in 0), 7 edge-rows,
                             * 8 edges in the units, 9 most in one unit */
#define TDIAG(c, k) (*(volatile u32 *)CACHE_THROUGH(&tdiag[c][k]))
#endif

#define DATA_TECHC3    45       /* 320x200, colours 0..7 */
#define DATA_TECHOV    46       /* 200 rows x 80 bytes (640 bits) */
#define DATA_TECHSIN   47       /* KOEA's SIN1024.INC, s16 */
#define DATA_TROLL     48       /* palette 768 + 320x200 */

#define FBB            ((volatile u8 *)0x24000000)
#define S324           324
#define ROW324(r)      (IMG_BYTE + (u32)(r) * S324)
#define BLACK324       (IMG_BYTE + 200 * S324)          /* 324 x 255 */
#define S640           640
#define ROW640(r)      (IMG_BYTE + (u32)(r) * S640)
#define PAD640         (IMG_BYTE + 200 * S640)          /* 352 x 0 */
#define UNITS          25
#define UROWS          8

typedef struct { s16 x, y; } __attribute__((aligned(4))) pt;
typedef struct {
    s16 y1, y2, x1, xc, dy, h, dir, bit;
    s16 qd, r;                          /* xc = q dy + r, qd = q dir */
    u32 rc;                             /* ceil(2^32 / dy) */
} edge;
typedef struct { s16 x, b; u32 key; } cst;     /* C: an edge at row key & 255 */

/* part_work */
#define CODE_OFF       0
#define CODE_MAX       4096
#define SIN_OFF        4096                     /* s16 sin1024[1024] */
#define PW_OFF         (SIN_OFF + 2048)         /* s8 power0[16][65] */
#define PAL_OFF        (PW_OFF + 1056)          /* u8 pal[16][48] */
#define RECIP_OFF      (PAL_OFF + 768)          /* u32 [201] */
#define P2_OFF         (RECIP_OFF + 816)        /* u32 1 << n */
#define CLIP_OFF       (P2_OFF + 128)           /* pt clipxy2[32], polyxy[32] */
#define STATE_OFF      (CLIP_OFF + 256)         /* struct techno_state */
#define AREA_OFF       (STATE_OFF + 768)
#define C3_OFF         AREA_OFF                 /* u32 [200][80] */
#define OV_OFF         (C3_OFF + 64000)         /* u32 [8000 + 4] */
#define T2_OFF         (OV_OFF + 32016)         /* u32 [256][2] */
#define KOE_END        (T2_OFF + 2048)
#define D_OFF          AREA_OFF                 /* (64000 bytes) */
#define TU_OFF         D_OFF                    /* u8 [2][8][320] (per CPU) */
#define UL_OFF         (TU_OFF + 2 * UROWS * 320)  /* u16 [EDGE_MAX * 25] */
#define UO_OFF         (UL_OFF + EDGE_MAX * UNITS * 2) /* u16 [26] */
#define SLOT_HW        (1 + 11 * 33)            /* polys; per poly n, 16 pts */
#define SLOT_BYTES     ((SLOT_HW * 2 + 3) & ~3)
#define SLOT_OFF       (D_OFF + 64000)
#define EDGE_OFF       (SLOT_OFF + 32 * SLOT_BYTES)
#define EDGE_MAX       (4 * 11 * 16)
#define DOIT_END       (EDGE_OFF + EDGE_MAX * 24)
/* diag variants (TECHNO_DIAG): C's edge states (master), A's nibble table */
#define CS_OFF         ((UO_OFF + 52 + 3) & ~3)  /* cst [EDGE_MAX] */
#define XT_OFF         (CS_OFF + EDGE_MAX * 8)   /* u16 [256] */
typedef char techno_work_fits[(KOE_END <= PART_WORK_BYTES &&
                               DOIT_END <= PART_WORK_BYTES &&
                               XT_OFF + 512 <= SLOT_OFF &&
                               sizeof(edge) == 24) ? 1 : -1];

#define W(v)           ((s16)(v))       /* the original's 16-bit ints */
#define WB             ((u8 *)part_work)

#if defined(__sh__) || defined(__SH2__)
#define HOT            __attribute__((section(".techno_hot"), noinline, used))
static inline u32 bswap(u32 v)
{
    u32 r;
    __asm__("swap.b %1,%0\n\tswap.w %0,%0\n\tswap.b %0,%0" : "=&r"(r) : "r"(v));
    return r;
}
#define LOADBE(p)      (*(p))
extern u8 _techno_hot_start[], _techno_hot_end[];
#else
#define HOT            __attribute__((noinline))
static inline u32 bswap(u32 v) { return __builtin_bswap32(v); }
#define LOADBE(p)      __builtin_bswap32(*(p))   /* host: little-endian */
#endif

/* ---- the frame's jobs (read by the slave after its cache purge) ---- */

struct koe_job {
    const u32 *c3, *ow, *t2, *p2;
    const s16 *sn;
    const s8 *pw;                       /* power0[sinuspower] + 32 */
    s32 cy, m0, yshift, ovon, overy, colbase, sr2;
    u32 gm[11];                         /* FB bytes the overlay was written to */
};

struct doit_job {
    u8 *tu;                             /* [2][8][320]: toggles (per CPU) */
    const u16 *ul, *uo;                 /* each unit's edges */
    const u32 *p2;                      /* 1 << n */
    s32 tm;                             /* diag: time each edge */
    const edge *e;
    s32 n, q;                           /* edges; FB long of image long 0 */
    /* diag variants: vb no unit lists, vc the master carries its edges'
     * x / b to its next unit (cs, key gen << 8 | row), va 4-bit toggles in
     * on-chip RAM (xt: byte -> 2 pixel bytes) */
    s32 vb, vc, va;
    u32 gen;
    cst *cs;
    const u16 *xt;
};

/* the part's state, in part_work (SDRAM is full, see the top); zeroed by
 * techno_init */
struct techno_state {
    struct koe_job kj;
    struct doit_job dj;
    void (*koe_unit_p)(u32), (*doit_unit_p)(u32);
    s16 *sint;
    s8 *pwtab;
    u8 *paltab;
    u32 *recip;
    pt *clipxy2, *polyxy;
    int dk, bb, flip_pending, pal_dirty, pend_pal;
    u32 pend_sft;
    /* the interference as shown: window (cx, cy) of the page; the overlay
     * written relative to (ox, oy) with its parameters */
    struct { s32 cx, cy, ox, oy, overx, overy, sinurot, power, ovon; } kd;
    int koe_dirty;
    int wb, wzy;                        /* wipe: shown */
    s16 ps_band[2], ps_zy[2], ps_ok[2]; /* wipe: in the buffers */
    int disp_page, disp_xpos, doit_dirty;
    int doit_n;                         /* 1..3 */
    int troll_x, ts_x[2];
    int phase, waited, sub;
    int pre_row, need_row;              /* the row read before the waitb */
    u32 t0;                             /* dis_setmframe(0) */
    /* KOEB / KOEA (each file has its own variables) */
    int kb_pal, kb_fader, kb_fc;
    int ka_pal, ka_patdir, ka_sinurot, ka_scrnrot, ka_overrot;
    int ka_scrnx, ka_scrny, ka_overx, ka_overy, ka_power, ka_powercnt, ka_fc;
    int crtc_col8, crtc_row;            /* CRTC start written (pixels, row) */
    int lat_col8, lat_row, pel;         /* latched at the waitb; pel pan */
    /* flash() and the wipe */
    u8 fl_base[48];
    int fl_i, fl_from_koea;
    int w_a, w_zy, w_zya;
    u32 r7_target;
    int r7_next;
    /* doit */
    int curpal, lasta;
    int d_count, d_pre, d_rot, d_rota, d_rot2, d_vm, d_vma, d_xpos, d_xposa;
    int d_repeat, d_plv, d_pl, d_shown, d_vpage, d_wx, d_wy;
    /* TROLL */
    const u8 *troll;
    int tr_count, tr_xposa, tr_c, tr_ripple, tr_ripplep;
    pt cl1, cl2;                        /* POLYCLIP clip_x1.. */
};
#define TS (*(struct techno_state *)(WB + STATE_OFF))
typedef char techno_state_fits[sizeof(struct techno_state) <= 768 ? 1 : -1];
#define koe_unit_p     TS.koe_unit_p
#define doit_unit_p    TS.doit_unit_p
#define kj             TS.kj
#define dj             TS.dj
#define sint           TS.sint
#define pwtab          TS.pwtab
#define paltab         TS.paltab
#define recip          TS.recip
#define clipxy2        TS.clipxy2
#define polyxy         TS.polyxy
#define dk             TS.dk
#define bb             TS.bb
#define flip_pending   TS.flip_pending
#define pal_dirty      TS.pal_dirty
#define pend_pal       TS.pend_pal
#define pend_sft       TS.pend_sft
#define kd             TS.kd
#define koe_dirty      TS.koe_dirty
#define wb             TS.wb
#define wzy            TS.wzy
#define ps_band        TS.ps_band
#define ps_zy          TS.ps_zy
#define ps_ok          TS.ps_ok
#define disp_page      TS.disp_page
#define disp_xpos      TS.disp_xpos
#define doit_dirty     TS.doit_dirty
#define doit_n         TS.doit_n
#define troll_x        TS.troll_x
#define ts_x           TS.ts_x
#define phase          TS.phase
#define waited         TS.waited
#define sub            TS.sub
#define pre_row        TS.pre_row
#define need_row       TS.need_row
#define t0             TS.t0
#define kb_pal         TS.kb_pal
#define kb_fader       TS.kb_fader
#define kb_fc          TS.kb_fc
#define ka_pal         TS.ka_pal
#define ka_patdir      TS.ka_patdir
#define ka_sinurot     TS.ka_sinurot
#define ka_scrnrot     TS.ka_scrnrot
#define ka_overrot     TS.ka_overrot
#define ka_scrnx       TS.ka_scrnx
#define ka_scrny       TS.ka_scrny
#define ka_overx       TS.ka_overx
#define ka_overy       TS.ka_overy
#define ka_power       TS.ka_power
#define ka_powercnt    TS.ka_powercnt
#define ka_fc          TS.ka_fc
#define crtc_col8      TS.crtc_col8
#define crtc_row       TS.crtc_row
#define lat_col8       TS.lat_col8
#define lat_row        TS.lat_row
#define pel            TS.pel
#define fl_base        TS.fl_base
#define fl_i           TS.fl_i
#define fl_from_koea   TS.fl_from_koea
#define w_a            TS.w_a
#define w_zy           TS.w_zy
#define w_zya          TS.w_zya
#define r7_target      TS.r7_target
#define r7_next        TS.r7_next
#define curpal         TS.curpal
#define lasta          TS.lasta
#define d_count        TS.d_count
#define d_pre          TS.d_pre
#define d_rot          TS.d_rot
#define d_rota         TS.d_rota
#define d_rot2         TS.d_rot2
#define d_vm           TS.d_vm
#define d_vma          TS.d_vma
#define d_xpos         TS.d_xpos
#define d_xposa        TS.d_xposa
#define d_repeat       TS.d_repeat
#define d_plv          TS.d_plv
#define d_pl           TS.d_pl
#define d_shown        TS.d_shown
#define d_vpage        TS.d_vpage
#define d_wx           TS.d_wx
#define d_wy           TS.d_wy
#define troll          TS.troll
#define tr_count       TS.tr_count
#define tr_xposa       TS.tr_xposa
#define tr_c           TS.tr_c
#define tr_ripple      TS.tr_ripple
#define tr_ripplep     TS.tr_ripplep
#define cl1            TS.cl1
#define cl2            TS.cl2

/* one interference row group: rows u*8..u*8+7 of the window */
static HOT void koe_unit(u32 u)
{
    const struct koe_job *j = &kj;
#ifdef TECHNO_DIAG
    u32 cpu = u >> 8;
    u16 tk0 = frt_read();
#endif
    u &= 255;                           /* (the CPU) */
    const u32 *t2 = j->t2;
    for (s32 y = (s32)u * UROWS; y < (s32)(u + 1) * UROWS; y++) {
        volatile u32 *d = (volatile u32 *)(FBB + IMG_BYTE + (u32)y * S324);
        s32 R = j->cy + y;
        const u32 *src = j->c3 + (R < 200 ? R : 399 - R) * 80;
        const u32 *dir = src + j->m0;           /* page long m0 + i */
        const u32 *mir = src + 159 - j->m0;     /* mirrored: mir[-i] */
        s32 nd = 80 - j->m0;                    /* longs before the mirror */
        s32 yo = y + j->yshift;                 /* overlay row */
        if (!j->ovon || (u32)yo >= 200) {
            for (s32 i = 0; i < 81; i++)
                d[i] = i < nd ? dir[i] : bswap(mir[-i]);
            continue;
        }
        s32 dd = j->pw[j->sn[(j->sr2 + 9 * (yo + 1)) & 1023] >> 3];
        u32 G = (u32)(640 * (j->overy + yo) + j->colbase + dd);
        const u32 *ow = j->ow + (G >> 5);
        u32 p2 = j->p2[G & 31];
        u32 hi = (u32)((unsigned long long)ow[0] * p2);
        for (s32 g = 0; g < 10; g++) {
            unsigned long long pr = (unsigned long long)ow[g + 1] * p2;
            u32 bits = (hi | (u32)(pr >> 32)) & j->gm[g];
            hi = (u32)pr;
            const u32 *e0 = t2 + ((bits >> 23) & 0x1FE);
            const u32 *e1 = t2 + ((bits >> 15) & 0x1FE);
            const u32 *e2 = t2 + ((bits >> 7) & 0x1FE);
            const u32 *e3 = t2 + ((bits << 1) & 0x1FE);
            volatile u32 *dg = d + 8 * g;
            s32 i0 = 8 * g;
            if (i0 + 8 <= nd) {
                const u32 *s = dir + i0;
                dg[0] = s[0] | e0[0]; dg[1] = s[1] | e0[1];
                dg[2] = s[2] | e1[0]; dg[3] = s[3] | e1[1];
                dg[4] = s[4] | e2[0]; dg[5] = s[5] | e2[1];
                dg[6] = s[6] | e3[0]; dg[7] = s[7] | e3[1];
            } else if (i0 >= nd) {
                const u32 *s = mir - i0;
                dg[0] = bswap(s[0]) | e0[0]; dg[1] = bswap(s[-1]) | e0[1];
                dg[2] = bswap(s[-2]) | e1[0]; dg[3] = bswap(s[-3]) | e1[1];
                dg[4] = bswap(s[-4]) | e2[0]; dg[5] = bswap(s[-5]) | e2[1];
                dg[6] = bswap(s[-6]) | e3[0]; dg[7] = bswap(s[-7]) | e3[1];
            } else {
                const u32 *ev[4] = { e0, e1, e2, e3 };
                for (s32 k = 0; k < 8; k++) {
                    s32 i = i0 + k;
                    u32 c = i < nd ? dir[i] : bswap(mir[-i]);
                    dg[k] = c | ev[k >> 1][k & 1];
                }
            }
        }
        {                                       /* long 80 (always mirrored) */
            u32 bits = (hi | (u32)(((unsigned long long)ow[11] * p2) >> 32))
                       & j->gm[10];
            d[80] = bswap(mir[-80]) | t2[(bits >> 23) & 0x1FE];
        }
    }
#ifdef TECHNO_DIAG
    TDIAG(cpu, 0) += (u16)(frt_read() - tk0);   /* unit times, units */
    TDIAG(cpu, 2) += 1;
#endif
}

/* one bars row group (unit u & 255 = rows u*8..u*8+7; u >> 8: the CPU).
 * As the original: each edge of the unit (its list: doit_render) toggles
 * its bit in each of its rows (drawline) in a toggle buffer TU of the 8
 * rows, then each row is XOR-filled from the left (blit16) into the frame
 * buffer, 4 pixels a long. Only the longs between the unit's leftmost and
 * rightmost toggle are read; outside them the colour is 0 (each plane's
 * toggles in a row come in pairs). A read long that is not 0 is cleared
 * (TU stays 0). An edge's x and b at the unit's first row: S(k) (see the
 * top); a row step: b += xc; while (b >= 0) { x += dir; b -= dy } = b +=
 * r; if (b >= 0) { x += dir; b -= dy } x += q dir (b is in -dy..0). */
#if defined(TECHNO_DIAG) || defined(TECHNO_VARS)    /* (VARS: host check) */
#define VB j->vb
#define VC j->vc
#define VA j->va
#else
#define VB 0
#define VC 0
#define VA 0
#endif
/* CCR (0xFFFFFE92): CP 0x10, TW 0x08, CE 0x01 (sh/start.s CacheControl;
 * TW: ways 2 / 3 become 2 KB RAM at 0xC0000000, each CPU its own) */
#define SH2_CCR        (*(volatile u8 *)0xFFFFFE92)
#define ONCHIP_RAM     0xC0000000u
static HOT void doit_unit(u32 ua)
{
    const struct doit_job *j = &dj;
    u32 u = ua & 255, cpu = ua >> 8;
    s32 r0 = (s32)u * UROWS, r1 = r0 + UROWS;
    s32 va = VA, vb = VB;
    u8 *TU = j->tu + cpu * (UROWS * 320);
    const u16 *xt = j->xt;
#if defined(__sh__) || defined(__SH2__)
    if (va) {                           /* variant A' (onchip_on) */
        TU = (u8 *)ONCHIP_RAM;
        xt = (const u16 *)(ONCHIP_RAM + UROWS * 160);
    }
#endif
    s32 carry = VC && cpu == 0;
    cst *cs = j->cs;
    u32 key = j->gen << 8 | (u32)r0;
    const edge *E = j->e;
    s32 xmin = 320, xmax = -1;
#ifdef TECHNO_DIAG
    u16 td0 = frt_read();
#endif
#ifdef TECHNO_DIAG
    /* counted in registers, written once a unit; the edge times only in
     * frames with j->tm (every other frame): reading the FRT per edge
     * costs time itself */
    u32 hits = 0, rows = 0, ys = 0, zs = 0, tm = (u32)j->tm;
    u16 te0 = 0, te1 = 0;
#endif
    const u16 *l = 0, *le = 0;
    s32 ie = 0, ne = 0;
    if (vb)
        ne = j->n;
    else {
        l = j->ul + j->uo[u];
        le = j->ul + j->uo[u + 1];
    }
    for (;;) {
        u32 idx;
        if (vb) {                       /* variant B: every edge */
            if (ie >= ne)
                break;
            idx = (u32)ie++;
            if (E[idx].y1 >= r1 || E[idx].y2 <= r0)     /* rows y1..y2-1 */
                continue;
        } else {
            if (l >= le)
                break;
            idx = *l++;
        }
        const edge *e = E + idx;
#ifdef TECHNO_DIAG
        if (tm)
            te0 = frt_read();
        hits++;
#endif
        s32 y1 = e->y1, y2 = e->y2;
        s32 x = e->x1, b, k0 = r0 - y1;
        if (k0 <= 0) {
            k0 = 0;
            b = -e->h;
        } else if (carry && cs[idx].key == key) {   /* variant C */
            x = cs[idx].x;
            b = cs[idx].b;
        } else {                        /* x after k0 rows (see the top) */
            s32 n = k0 * e->xc - e->h, st = 0;
            if (n >= 0)
                st = (s32)(((unsigned long long)(u32)n * e->rc) >> 32) + 1;
            x += e->dir > 0 ? st : -st;
            b = n - st * e->dy;
        }
        s32 nr = (y2 < r1 ? y2 : r1) - (y1 + k0);
        s32 qd = e->qd, r = e->r, dy = e->dy, dir = e->dir;
        u8 bit = (u8)e->bit;
        if (x < xmin)
            xmin = x;
        if (x > xmax)
            xmax = x;
#ifdef TECHNO_DIAG
        rows += (u32)nr;
        if (tm) {
            te1 = frt_read();
            ys += (u16)(te1 - te0);
        }
#endif
        if (va) {                       /* left pixel in the high nibble */
            u8 *pr = TU + (y1 + k0 - r0) * 160;
            u32 bh = (u32)bit << 4, bx2 = bh ^ bit;
            for (;;) {
                pr[x >> 1] ^= (u8)(bh ^ (bx2 & (0u - ((u32)x & 1))));
                if (--nr <= 0)
                    break;
                s32 st = qd;
                b += r;
                if (b >= 0) {
                    st += dir;
                    b -= dy;
                }
                pr += 160;
                x += st;
            }
        } else {
            u8 *p = TU + (y1 + k0 - r0) * 320 + x;
            for (;;) {
                *p ^= bit;
                if (--nr <= 0)
                    break;
                s32 st = qd;
                b += r;
                if (b >= 0) {
                    st += dir;
                    b -= dy;
                }
                p += 320 + st;
                x += st;
            }
        }
        if (x < xmin)                   /* (x is monotonic) */
            xmin = x;
        if (x > xmax)
            xmax = x;
        if (carry && y2 > r1) {         /* C: x / b at row r1 */
            s32 st = qd;
            b += r;
            if (b >= 0) {
                st += dir;
                b -= dy;
            }
            cs[idx].x = (s16)(x + st);
            cs[idx].b = (s16)b;
            cs[idx].key = key + UROWS;
        }
#ifdef TECHNO_DIAG
        if (tm)
            zs += (u16)(frt_read() - te1);
#endif
    }
#ifdef TECHNO_DIAG
    u16 td1 = frt_read();
    TDIAG(cpu, 5) += ys;
    TDIAG(cpu, 6) += zs;
    TDIAG(cpu, 7) += rows;
    TDIAG(cpu, 8) += hits;
    if (hits > TDIAG(cpu, 9))
        TDIAG(cpu, 9) = hits;
#endif
    s32 q = j->q, n = 81 - q;
    if (n > 80)
        n = 80;
    if (va) {                           /* 8 pixels a toggle long */
        s32 lo = xmin >> 3, hi = (xmax >> 3) + 1;
        if (hi <= lo)
            lo = hi = 0;
        s32 z = 2 * lo < n ? 2 * lo : n;
        for (s32 rr = 0; rr < UROWS; rr++) {
            volatile u32 *f = (volatile u32 *)(FBB + IMG_BYTE + (u32)(r0 + rr) * S324);
            for (s32 i = 0; i < q; i++)
                f[i] = 0;
            f += q;
            if (q == 0)
                f[80] = 0;
            u32 *tl = (u32 *)(TU + rr * 160);
            s32 k = 0;
            for (; k < z; k++)
                f[k] = 0;
            u32 cc = 0, c8 = 0;
            k = 2 * lo;
            for (s32 i = lo; i < hi; i++, k += 2) {
                u32 L = tl[i], h, g;
                if (L) {
                    tl[i] = 0;
                    L = LOADBE(&L);
                    L ^= L >> 4;
                    L ^= L >> 8;
                    L ^= L >> 16;
                    L ^= cc;
                    c8 = L & 15;
                    cc = c8 * 0x11111111u;
                    c8 *= 0x01010101u;
                    h = (u32)xt[L >> 24] << 16 | xt[(L >> 16) & 255];
                    g = (u32)xt[(L >> 8) & 255] << 16 | xt[L & 255];
                } else {
                    h = g = c8;
                }
                if (k < n)
                    f[k] = h;
                if (k + 1 < n)
                    f[k + 1] = g;
            }
            for (; k < n; k++)
                f[k] = 0;
        }
    } else {
    s32 lo = xmin >> 2, hi = (xmax >> 2) + 1;
    if (hi <= lo)
        lo = hi = 0;
    for (s32 rr = 0; rr < UROWS; rr++) {
        volatile u32 *f = (volatile u32 *)(FBB + IMG_BYTE + (u32)(r0 + rr) * S324);
        for (s32 i = 0; i < q; i++)
            f[i] = 0;
        f += q;
        if (q == 0)
            f[80] = 0;
        u32 *tl = (u32 *)(TU + rr * 320);
        s32 i = 0, e1 = lo < n ? lo : n;
        for (; i < e1; i++)
            f[i] = 0;
        u32 cc = 0;
        for (; i < hi; i++) {
            u32 L = tl[i];
            if (L) {
                tl[i] = 0;
                L = LOADBE(&L);
                L ^= L >> 8;
                L ^= L >> 16;
                L ^= cc;
                cc = (L & 15) * 0x01010101u;
                if (i < n)
                    f[i] = L;
            } else if (i < n) {
                f[i] = cc;
            }
        }
        for (; i < n; i++)
            f[i] = 0;
    }
    }
#ifdef TECHNO_DIAG
    u16 td2 = frt_read();
    TDIAG(cpu, 0) += (u16)(td1 - td0);
    TDIAG(cpu, 1) += (u16)(td2 - td1);
    TDIAG(cpu, 2) += 1;
#endif
}

/* variant A': this CPU's toggle buffer (1280 bytes, all 0) and the
 * nibble table in its on-chip RAM (379a253: purge when turning it on, not
 * when turning it off) */
static void onchip_on(void)
{
#if defined(__sh__) || defined(__SH2__)
    SH2_CCR = 0x10;                     /* purge, cache off */
    SH2_CCR = 0x09;                     /* TW + CE */
    volatile u32 *z = (volatile u32 *)ONCHIP_RAM;
    for (int i = 0; i < UROWS * 160 / 4; i++)
        z[i] = 0;
    const u32 *x = (const u32 *)dj.xt;
    for (int i = 0; i < 128; i++)
        z[UROWS * 160 / 4 + i] = x[i];
#endif
}

static void onchip_off(void)
{
#if defined(__sh__) || defined(__SH2__)
    SH2_CCR = 0x00;                     /* cache off */
    SH2_CCR = 0x01;                     /* CE (all 4 ways cache) */
#endif
}


/* JOB_TECHNO: a = 1 interference, 2 bars */
void techno_slave(u32 kind, u32 a, const void *b, u32 seq)
{
    (void)kind; (void)b;
    u32 tag = SPLIT_SLAVE_TAG(seq);
    cache_purge();
    void (*fn)(u32) = a == 1 ? koe_unit_p : doit_unit_p;
    u32 n = UNITS;
    int oc = a == 2 && dj.va;
    if (oc)
        onchip_on();
#ifdef TECHNO_DIAG
    u16 ts0 = frt_read();
    u32 m0 = mixer_ticks_sum;
    SPLIT(1, tag, n, fn(u | 256),
          { TDIAG(1, 3) = (u16)(frt_read() - ts0); TDIAG(1, 4) = mixer_ticks_sum - m0; });
#else
    SPLIT(1, tag, n, fn(u | 256), );
#endif
    if (oc)
        onchip_off();
}

#ifdef TECHNO_DIAG
static u16 td_w, td_rest, td_p, td_p1, td_fill;
static u32 td_frames, td_k;
/* variants, 4 frames each (the first not counted): 0 as is, 1 B, 2 C,
 * 3 A', 4 B + C + A'; per variant frames, sum A, max A, sum P, sum W */
static u32 td_var, td_vf, vs[5][5];
#endif
static void run_units(u32 a)
{
    void (*fn)(u32) = a == 1 ? koe_unit_p : doit_unit_p;
#ifdef TECHNO_DIAG
    for (int c = 0; c < 2; c++)
        for (int k = 0; k < 10; k++)
            TDIAG(c, k) = 0;
#endif
    u32 n = UNITS;
    split_post(JOB_TECHNO, a, 0, n);
    int oc = a == 2 && dj.va;
    if (oc)
        onchip_on();
    u32 w = SPLIT(0, 0, n, fn(u), );
#ifdef TECHNO_DIAG
    u16 tw0 = frt_read();
    u32 m2 = TDIAG(0, 2);
#endif
    SPLIT_REST(w, n, fn(u));
#ifdef TECHNO_DIAG
    td_w = (u16)(frt_read() - tw0);     /* wait for the slave + its rest */
    td_rest = TDIAG(0, 2) - m2;
    td_k = w < n ? SPLIT_NUM(SPLIT_CT(split_from)) : n;   /* master's units */
#endif
    if (oc)
        onchip_off();
}

/* ---- tables ---- */


/* KOEA.ASM:442-476 (8 entries a window, two copies) */
static const u8 koea_lv1[16] = { 30, 60, 50, 40, 30, 20, 10, 0, 30, 60, 50, 40, 30, 20, 10, 0 };
static const u8 koea_lv2[16] = { 0, 10, 20, 30, 40, 50, 60, 30, 0, 10, 20, 30, 40, 50, 60, 30 };

static void make_tables(void)
{
    const u8 *sn = demo_data(DATA_TECHSIN, 0);
    sint = (s16 *)(WB + SIN_OFF);
    for (int i = 0; i < 1024; i++)
        sint[i] = (s16)(sn[2 * i] << 8 | sn[2 * i + 1]);
    pwtab = (s8 *)(WB + PW_OFF);
    for (int b = 0; b < 16; b++)                /* KOE.C:173-191 */
        for (int v = -32; v <= 32; v++)
            pwtab[b * 65 + v + 32] = (s8)(b == 15 ? v : v * b / 15);
    paltab = WB + PAL_OFF;
    for (int c = 0; c < 16; c++) {              /* KOE.C:119-168 */
        static const u8 lv[5][3] = {
            { 0, 0, 0 }, { 38 * 64 / 111, 33 * 64 / 111, 44 * 64 / 111 },
            { 52 * 64 / 111, 45 * 64 / 111, 58 * 64 / 111 },
            { 67 * 64 / 111, 61 * 64 / 111, 73 * 64 / 111 },
            { 83 * 64 / 111, 77 * 64 / 111, 89 * 64 / 111 } };
        for (int a = 0; a < 16; a++) {
            int x = (a & 1) + (a >> 1 & 1) + (a >> 2 & 1) + (a >> 3 & 1);
            int r = lv[x][0] * (10 + c * 9 / 9) / 10;
            int g = lv[x][1] * (10 + c * 7 / 9) / 10;
            int bl = lv[x][2] * (10 + c * 5 / 9) / 10;
            u8 *p = paltab + c * 48 + a * 3;
            p[0] = (u8)(r > 63 ? 63 : r);
            p[1] = (u8)(g > 63 ? 63 : g);
            p[2] = (u8)(bl > 63 ? 63 : bl);
        }
    }
    recip = (u32 *)(WB + RECIP_OFF);
    recip[0] = recip[1] = 0;                    /* (dy 1: one row, no step) */
    for (u32 d = 2; d <= 200; d++)
        recip[d] = 0xFFFFFFFFu / d + 1;
    u32 *p2 = (u32 *)(WB + P2_OFF);
    for (int i = 0; i < 32; i++)
        p2[i] = 1u << i;
    clipxy2 = (pt *)(WB + CLIP_OFF);
    polyxy = clipxy2 + 32;
    clipxy2[0].x = clipxy2[0].y = 0;            /* (the original's 0s) */
    polyxy[0].x = polyxy[0].y = 0;
}

/* the c3 page and the overlay stream (KOEA's init_interference) */
static void make_koe(void)
{
    u32 *c3 = (u32 *)(WB + C3_OFF);
    const u32 *s = (const u32 *)demo_data(DATA_TECHC3, 0);
    for (int i = 0; i < 16000; i++)
        c3[i] = s[i];
    u32 *ow = (u32 *)(WB + OV_OFF);
    const u32 *o = (const u32 *)demo_data(DATA_TECHOV, 0);
    for (int r = 0; r < 400; r++) {             /* rows 399 - y = row y */
        const u32 *sr = o + (r < 200 ? r : 399 - r) * 20;
        for (int i = 0; i < 20; i++)
            ow[r * 20 + i] = sr[i];
    }
    for (int i = 0; i < 4; i++)
        ow[8000 + i] = 0;
    u32 *t2 = (u32 *)(WB + T2_OFF);
    for (int v = 0; v < 256; v++)
        for (int h = 0; h < 2; h++) {
            u32 l = 0;
            for (int k = 0; k < 4; k++)
                l = l << 8 | ((v >> (7 - 4 * h - k)) & 1 ? 8 : 0);
            t2[2 * v + h] = l;
        }
    kj.c3 = c3;
    kj.ow = ow;
    kj.t2 = t2;
    kj.p2 = (const u32 *)(WB + P2_OFF);
    kj.sn = sint;
}

/* ---- frame buffer helpers ---- */

/* bytes off..off+n-1 of the back buffer = c (VDP fill, sh/hw.h; even) */
static void fb_fill(u32 off, u32 n, u8 c)
{
    u32 w = off >> 1, e = (off + n) >> 1;
    while (w < e) {
        u32 be = (w | 255) + 1;
        if (be > e)
            be = e;
        while (MARS_VDP_FBCTL & MARS_VDP_FEN) ;
        MARS_VDP_FILLEN = (u16)(be - w - 1);
        MARS_VDP_FILADR = (u16)w;
        MARS_VDP_FILDAT = (u16)(c << 8 | c);
        w = be;
    }
    while (MARS_VDP_FBCTL & MARS_VDP_FEN) ;
}

#ifdef PART_PROF
#define TEXT_Y  206                     /* 320-byte lines after BLACK324 */
static u16 t_draw, t_max, n_over;
/* measurement line row: buf .. q padded with spaces to 26 cells */
static void tline(int row, char *buf, char *q)
{
    while (q < buf + 26)
        *q++ = ' ';
    *q = 0;
    text_draw(4, TEXT_Y + row * TEXT_CH, buf);
}
#ifdef TECHNO_DIAG
#define TEXT_LINES 11
/* the interference (dk 1): koed[0] calls (VBlanks it ran), koed[1] calls with
 * 2 or more steps, koed[2] most steps in one call, koed[3] frames drawn,
 * koed[4] largest A */
/* kp[g]: by sinuspower group g (0 | 1-5 | 6-10 | 11-15): frames, units,
 * sum of unit times, sum of the slave's mixer time */
static u32 kp[4][4];
static u32 koed[9];             /* 5..8: at the largest A: master units,
                                 * wait, slave job, slave mixer */
static u32 tv = 1, tvd[2];     /* lines 3..8: version, drawn in buffer */
/* the bars frame with the largest A: its parts; the wipe's largest A with
 * the full fill (lf) and without (ln) */
static u32 bx[21];
static u16 lf, ln;
#else
#define TEXT_LINES 2
#endif
static int text_n = 2;          /* lines shown (diag: 8 once drawn) */
#endif

/* back buffer line table: S324 rows from byte t */
static void lines324(u32 t)
{
    volatile u16 *lt = MARS_FRAMEBUFFER;
    u32 o = t & ~1u;
    for (int i = 0; i < 256; i++) {
        int y = i - IMG_TOP;
        u32 byte = (y >= 0 && y < IMG_H) ? ROW324(y) + o : BLACK324;
        lt[i] = (u16)(byte >> 1);
    }
#ifdef PART_PROF
    for (int i = 0; i < text_n * TEXT_CH; i++)
        lt[IMG_TOP + 2 + i] = (u16)((IMG_BYTE + (u32)(TEXT_Y + i) * IMG_W) >> 1);
#endif
}

/* back buffer line table: S640 rows from pixel x */
static void lines640(u32 x)
{
    volatile u16 *lt = MARS_FRAMEBUFFER;
    u32 o = x & ~1u;
    for (int i = 0; i < 256; i++) {
        int y = i - IMG_TOP;
        u32 byte = (y >= 0 && y < IMG_H) ? ROW640(y) + o : PAD640;
        lt[i] = (u16)(byte >> 1);
    }
}

/* ---- display state ---- */

enum { DK_NONE, DK_KOE, DK_PLAIN, DK_DOIT, DK_TROLL };

/* the interference as shown: window (cx, cy) of the page; the overlay
 * written relative to (ox, oy) with its parameters */

static void koe_render(void)
{
    s32 k = kd.cx & 3, sl = kd.ox & 7;
    kj.cy = kd.cy;
    kj.m0 = (kd.cx - k) >> 2;
    kj.yshift = kd.cy - kd.oy;
    kj.ovon = kd.ovon;
    kj.overy = kd.overy;
    kj.colbase = kd.overx - 7 + kd.cx - kd.ox - k;
    kj.sr2 = kd.sinurot >> 1;
    kj.pw = pwtab + kd.power * 65 + 32;
    /* FB byte b is the overlay's if it is in the 44 bytes KOEA wrote:
     * VRAM columns ox - sl .. ox - sl + 351 */
    s32 b0 = kd.ox - sl - kd.cx + k, b1 = b0 + 352;
    for (int g = 0; g < 11; g++) {
        u32 m = 0;
        for (int i = 0; i < 32; i++) {
            s32 b = 32 * g + i;
            if (b >= b0 && b < b1)
                m |= 0x80000000u >> i;
        }
        kj.gm[g] = m;
    }
    run_units(1);
    lines324((u32)k);
    pend_sft = (u32)k & 1;
}

/* wipe: bands < wb all colour 0, band wb rows < wzy; the rest colour 15 */

static int plain_same(void)
{
    return ps_ok[bb] && ps_band[bb] == wb && ps_zy[bb] == wzy;
}

static void plain_render(void)
{
    if (!ps_ok[bb]) {
        for (int y = 0; y < IMG_H; y++) {
            volatile u32 *d = (volatile u32 *)(FBB + ROW324(y));
            for (int i = 0; i < 81; i++)
                d[i] = 0x0F0F0F0Fu;
        }
        ps_ok[bb] = 1;
#ifdef TECHNO_DIAG
        td_fill = 1;
#endif
        ps_band[bb] = 0;
        ps_zy[bb] = 0;
    }
    for (int band = ps_band[bb]; band <= wb && band < 4; band++) {
        int ya = band == ps_band[bb] ? ps_zy[bb] : 0;
        int yb = band == wb ? wzy : IMG_H;
        for (int y = ya; y < yb; y++) {
            volatile u32 *d = (volatile u32 *)(FBB + ROW324(y)) + band * 20;
            for (int i = 0; i < 20; i++)
                d[i] = 0;
        }
    }
    ps_band[bb] = (s16)wb;
    ps_zy[bb] = (s16)wzy;
    lines324(0);
    pend_sft = 0;
}

/* bars: 4 planes of the shown page; slots[page * 4 + plane] */
static s16 *slot(int page, int plane)
{
    return (s16 *)(WB + SLOT_OFF + (page * 4 + plane) * SLOT_BYTES);
}

static int add_edges(edge *e, int n, const s16 *sl, int bit)
{
    int np = sl[0];
    const s16 *p = sl + 1;
    for (int k = 0; k < np; k++, p += 33) {
        int m = p[0];
        const s16 *v = p + 1;
        for (int i = 0; i < m; i++) {
            int a = i, b = i + 1 < m ? i + 1 : 0;
            int x1 = v[2 * a], y1 = v[2 * a + 1], x2 = v[2 * b], y2 = v[2 * b + 1];
            if (y1 == y2)                       /* drawline: je @@0 */
                continue;
            if (y1 > y2) {
                int t = x1; x1 = x2; x2 = t;
                t = y1; y1 = y2; y2 = t;
            }
            edge *q = e + n++;
            q->y1 = (s16)y1;
            q->y2 = (s16)y2;
            q->x1 = (s16)x1;
            q->dy = (s16)(y2 - y1);
            q->h = (s16)(q->dy >> 1);
            if (x1 < x2) {                      /* cmp ax,dx; jl @@r */
                q->dir = 1;
                q->xc = (s16)(x2 - x1);
            } else {
                q->dir = -1;
                q->xc = (s16)(x1 - x2);
            }
            q->bit = (s16)bit;
            q->rc = recip[q->dy];
            {                           /* xc / dy (dy 1: one row, unused) */
                u32 qq = (u32)(((unsigned long long)(u32)q->xc * q->rc) >> 32);
                q->r = (s16)(q->xc - (s32)qq * q->dy);
                q->qd = (s16)(q->dir > 0 ? (s32)qq : -(s32)qq);
            }
        }
    }
    return n;
}


static void doit_render(void)
{
#ifdef TECHNO_DIAG
    u16 tp = frt_read();
#endif
    edge *e = (edge *)(WB + EDGE_OFF);
    int n = 0;
    for (int q = 0; q < 4; q++)
        n = add_edges(e, n, slot(disp_page, q), 1 << q);
#ifdef TECHNO_DIAG
    td_p1 = (u16)(frt_read() - tp);
    dj.tm = 0;                          /* (no edge times: variants) */
    ++td_frames;
    if (++td_vf >= 4) {
        td_vf = 0;
        if (++td_var >= 5)
            td_var = 0;
    }
    dj.vb = td_var == 1 || td_var == 4;
    dj.vc = td_var == 2 || td_var == 4;
    dj.va = td_var == 3 || td_var == 4;
#endif
#ifdef TECHNO_VARS
    {
        extern int techno_vars;
        dj.vb = techno_vars & 1;
        dj.vc = techno_vars >> 1 & 1;
        dj.va = techno_vars >> 2 & 1;
    }
#endif
    if (!dj.xt) {                       /* A': byte -> 2 pixels (the area
                                         * is the interference's before) */
        u16 *xt = (u16 *)(WB + XT_OFF);
        for (int v = 0; v < 256; v++)
            xt[v] = (u16)((v >> 4) << 8 | (v & 15));
    }
    dj.gen++;
    dj.cs = (cst *)(WB + CS_OFF);
    dj.xt = (const u16 *)(WB + XT_OFF);
    /* each unit's edges (rows y1..y2-1, y2 <= 199) */
    u16 *uo = (u16 *)(WB + UO_OFF), *ul = (u16 *)(WB + UL_OFF);
    if (!dj.vb) {
    for (int u = 0; u <= UNITS; u++)
        uo[u] = 0;
    for (int i = 0; i < n; i++)
        for (int u = e[i].y1 >> 3; u <= (e[i].y2 - 1) >> 3; u++)
            uo[u + 1]++;
    for (int u = 0; u < UNITS; u++)
        uo[u + 1] = (u16)(uo[u + 1] + uo[u]);
    {
        u16 pos[UNITS];
        for (int u = 0; u < UNITS; u++)
            pos[u] = uo[u];
        for (int i = 0; i < n; i++)
            for (int u = e[i].y1 >> 3; u <= (e[i].y2 - 1) >> 3; u++)
                ul[pos[u]++] = (u16)i;
    }
    }
    dj.tu = WB + TU_OFF;
    dj.ul = ul;
    dj.uo = uo;
    dj.p2 = (const u32 *)(WB + P2_OFF);
    dj.e = e;
    dj.n = n;
    /* pixel x shows bar column x - s (doit3's window; doit1 / 2 show it
     * at xpos 320); the line table starts at t so that column 0 is at a
     * long: t + s = 4 q */
    u32 s = (u32)(320 - disp_xpos);
    u32 t = (0u - s) & 3;
    dj.q = (s32)((t + s) >> 2);
#ifdef TECHNO_DIAG
    td_p = (u16)(frt_read() - tp);
#endif
    run_units(2);
    lines324(t);
    pend_sft = t & 1;
}

/* TROLL: the line table of a buffer for the window at xpos */

static void present(void)
{
    int flip = 0;
#ifdef PART_PROF
    u16 tp0 = frt_read();
#endif
    switch (dk) {
    case DK_KOE:
        if (koe_dirty) {
            koe_render();
            koe_dirty = 0;
            flip = 1;
        }
        break;
    case DK_PLAIN:
        if (!plain_same()) {
            plain_render();
            flip = 1;
        }
        break;
    case DK_DOIT:
        if (doit_dirty) {
            doit_render();
            doit_dirty = 0;
            flip = 1;
        }
        break;
    case DK_TROLL:
        if (ts_x[bb] != troll_x) {
            lines640((u32)troll_x);
            ts_x[bb] = troll_x;
            pend_sft = (u32)troll_x & 1;
            flip = 1;
        }
        break;
    }
#ifdef PART_PROF
    if (flip && dk != DK_TROLL) {
        t_draw = (u16)(frt_read() - tp0);
        if (t_draw > t_max)
            t_max = t_draw;
        if (t_draw > 12000)
            n_over++;
#ifdef TECHNO_DIAG
        if (dk == DK_DOIT && dj.tm && t_draw > bx[20]) {
            bx[20] = t_draw;                /* frames with the edge times */
            bx[14] = TDIAG(0, 5); bx[15] = TDIAG(0, 6);
            bx[16] = TDIAG(1, 5); bx[17] = TDIAG(1, 6);
            tv++;
        }
        if (dk == DK_DOIT && td_vf != 0) {
            u32 *v = vs[td_var];
            v[0]++;
            v[1] += t_draw;
            if (t_draw > v[2])
                v[2] = t_draw;
            v[3] += td_p;
            v[4] += td_w;
            if (td_vf == 3)
                tv++;
        }
        if (dk == DK_DOIT && !dj.tm && t_draw > bx[0]) {
            bx[0] = t_draw; bx[1] = td_p; bx[2] = td_w; bx[3] = TDIAG(0, 2);
            bx[4] = td_rest; bx[5] = TDIAG(0, 0); bx[6] = TDIAG(0, 1);
            bx[7] = TDIAG(1, 0); bx[8] = TDIAG(1, 1); bx[9] = TDIAG(1, 3);
            bx[10] = TDIAG(1, 4);
            bx[11] = doit_unit_p != doit_unit;  /* 1: runs from SDRAM, 0: ROM */
            bx[12] = TDIAG(0, 9) > TDIAG(1, 9) ? TDIAG(0, 9) : TDIAG(1, 9);
            bx[13] = TDIAG(0, 8) + TDIAG(1, 8); /* edges in all units */
            bx[19] = td_p1;                     /* of P: add_edges */
            bx[18] = TDIAG(0, 7) + TDIAG(1, 7);  /* edge-rows (toggles) */
            tv++;
        }
        if (dk == DK_PLAIN) {
            if (td_fill) { if (t_draw > lf) { lf = t_draw; tv++; } }
            else if (t_draw > ln) { ln = t_draw; tv++; }
        }
        td_fill = 0;
        if (dk == DK_KOE) {
            koed[3]++;
            {
                int g = kd.power == 0 ? 0 : kd.power <= 5 ? 1 : kd.power <= 10 ? 2 : 3;
                kp[g][0]++;
                kp[g][1] += TDIAG(0, 2) + TDIAG(1, 2);
                kp[g][2] += TDIAG(0, 0) + TDIAG(1, 0);
                kp[g][3] += TDIAG(1, 4);
            }
            if (t_draw > koed[4]) {
                koed[4] = t_draw;
                koed[5] = td_k;
                koed[6] = td_w;
                koed[7] = TDIAG(1, 3);
                koed[8] = TDIAG(1, 4);
            }
        }
#endif
        /* longs only, in the part's free colours 254 / 253, each line
         * padded to 26 cells (no clearing). Reading the frame buffer
         * byte by byte to recolour the text took the 8-line diag build
         * about 0.5 s a frame (2026-12-07 hardware: the interference
         * updated about twice a second). */
        text_colors(254, 253);
        char buf[40], *q = buf;
        q = text_str(q, "A"); q = text_udec(q, t_draw, 1);
        q = text_str(q, " X"); q = text_udec(q, t_max, 1);
        q = text_str(q, " F"); q = text_udec(q, SHARED->s_mix_late, 1);
        q = text_str(q, " U"); q = text_udec(q, SHARED->s_underruns, 1);
        tline(0, buf, q);
        q = buf;
        q = text_str(q, "O"); q = text_udec(q, n_over, 1);
        q = text_str(q, " D"); q = text_udec(q, (u32)dk, 1);
        q = text_str(q, " E"); q = text_udec(q, (u32)dj.n, 1);
        tline(1, buf, q);
#ifdef TECHNO_DIAG
        /* lines 3..8 only when they changed, in each buffer; not while
         * the interference runs (they stay still there) */
        if (dk != DK_KOE && tvd[bb] != tv) {
        tvd[bb] = tv;
        /* lines 3..7: variant 0..4: average A, largest A, average P,
         * average W (diag-only divisions) */
        for (int k = 0; k < 5; k++) {
            const u32 *v = vs[k];
            u32 c = v[0] ? v[0] : 1;
            q = buf;
            q = text_udec(q, (u32)k, 1);
            q = text_str(q, "A"); q = text_udec(q, v[1] / c, 1);
            q = text_str(q, "X"); q = text_udec(q, v[2], 1);
            q = text_str(q, "P"); q = text_udec(q, v[3] / c, 1);
            q = text_str(q, "W"); q = text_udec(q, v[4] / c, 1);
            tline(2 + k, buf, q);
        }
        q = buf;
#ifdef MIX_AB
        /* line 8: average FRT counts a sound buffer, per-sample mixer (O)
         * and mix_seg (N), each every other buffer (sh/mixer.c) */
        q = text_str(q, "MO"); q = text_udec(q, mix_ab[1][1] ? mix_ab[1][0] / mix_ab[1][1] : 0, 1);
        q = text_str(q, " MN"); q = text_udec(q, mix_ab[0][1] ? mix_ab[0][0] / mix_ab[0][1] : 0, 1);
        q = text_str(q, " N"); q = text_udec(q, mix_ab[0][1], 1);
        q = text_str(q, " T"); q = text_udec(q, SHARED->s_mix2_bad, 1);
#else
        q = text_str(q, "KV"); q = text_udec(q, koed[0], 1);
        q = text_str(q, " KF"); q = text_udec(q, koed[3], 1);
        q = text_str(q, " K2"); q = text_udec(q, koed[1], 1);
        q = text_str(q, " KS"); q = text_udec(q, koed[2], 1);
#endif
        tline(7, buf, q);
        q = buf;
        q = text_str(q, "KA"); q = text_udec(q, koed[4], 1);
        q = text_str(q, "K"); q = text_udec(q, koed[5], 1);
        q = text_str(q, "W"); q = text_udec(q, koed[6], 1);
        q = text_str(q, "J"); q = text_udec(q, koed[7], 1);
        q = text_str(q, "M"); q = text_udec(q, koed[8], 1);
        tline(8, buf, q);
        /* lines 10..11: per sinuspower group g: g:unit time/mixer a frame */
        for (int r = 0; r < 2; r++) {
            q = buf;
            for (int g = 2 * r; g < 2 * r + 2; g++) {
                const u32 *v = kp[g];
                q = text_udec(q, (u32)g, 1);
                q = text_str(q, ":");
                q = text_udec(q, v[1] ? v[2] / v[1] : 0, 1);
                q = text_str(q, "-");
                q = text_udec(q, v[0] ? v[3] / v[0] : 0, 1);
                q = text_str(q, " ");
            }
            tline(9 + r, buf, q);
        }
        if (tvd[0] && tvd[1])
            text_n = TEXT_LINES;
        }
#endif
        text_colors(PAL_TEXT_FG, PAL_TEXT_BG);
    }
#endif
    if (flip) {
        video_flip_request();
        flip_pending = 1;
    }
    pend_pal |= pal_dirty;
    pal_dirty = 0;
}

/* what the last call drew and set: shown from this VBlank */
static void apply_pending(void)
{
    if (flip_pending) {
        video_flip_wait();
        flip_pending = 0;
        bb ^= 1;
        MARS_VDP_SHIFT = (u16)pend_sft;
    }
    if (pend_pal) {
        if (pend_pal & 2) {
            demo_dac_upload();
        } else {
            u16 p[16];
            for (int i = 0; i < 16; i++) {
                const u8 *c = &demo_dac[i * 3];
                p[i] = (u16)((c[0] >> 1) | (c[1] >> 1) << 5 | (c[2] >> 1) << 10);
            }
            video_set_palette(p, 0, 16);
        }
        pend_pal = 0;
    }
#ifdef PART_PROF
    {
        static const u16 tp[2] = { COLOR(0, 0, 8), COLOR(31, 0, 0) };
        video_set_palette(tp, 253, 2);
    }
#endif
}

/* colours 0..15 = p (6-bit) */
static void set16(const u8 *p)
{
    for (int i = 0; i < 48; i++)
        demo_dac[i] = p[i];
    pal_dirty |= 1;
}

/* the whole palette now (black screens before blocking set-ups) */
static void dac_now(void)
{
    demo_dac_upload();
    pal_dirty = pend_pal = 0;
}

/* ---- the original's routines ---- */

enum {
    T_WAIT, T_RESET, T_KOEB, T_KOEA, T_FLASH, T_MUS3, T_ROW7, T_WIPE,
    T_DOIT, T_TLOAD, T_TPOS, T_SLIDE, T_RIPPLE, T_HOLD, T_DONE
};

static s32 mframe(void)
{
    return (s32)(SHARED->s_tick_count - t0);
}

static int mus_row(void)
{
    return (int)(demo_mus_pos() & 0xFF);
}

/* KOEB / KOEA state (each file has its own variables) */

/* flash() and the wipe */

/* doit */

/* TROLL */

static void flash_set(int i)            /* KOE.C:94-100 */
{
    u8 p[48];
    for (int a = 0; a < 48; a++)
        p[a] = (u8)((fl_base[a] * (256 - i) + 63 * i) >> 8);
    set16(p);
}

/* KOEB.ASM:215-245 mixpal of pal0 at palanimc, colours 0..7 and 8..15 */
static void koeb_palette(void)
{
    static const u8 pal0[16][3] = { { 0, 30, 40 }, { 0 }, { 0 }, { 0 }, { 0 },
        { 0 }, { 0 }, { 0 }, { 0, 30, 40 }, { 0 }, { 0 }, { 0 }, { 0 }, { 0 },
        { 0 }, { 0 } };
    u8 p[48];
    for (int i = 0; i < 24; i++) {
        int v = pal0[kb_pal / 3 + i / 3][i % 3], o;
        if (kb_fader <= 256) {
            o = v * kb_fader >> 8;
        } else {
            o = v + kb_fader - 256;
            if (o >= 64)
                o = 63;
        }
        p[i] = p[24 + i] = (u8)o;
    }
    set16(p);
}

/* KOEA.ASM:757-777 */
static void koea_palette(void)
{
    u8 p[48];
    for (int i = 0; i < 8; i++) {
        int v1 = koea_lv1[ka_pal / 3 + i], v2 = koea_lv2[ka_pal / 3 + i];
        p[i * 3] = (u8)v1;
        p[i * 3 + 1] = (u8)(v1 * 8 / 9);
        p[i * 3 + 2] = (u8)v1;
        p[24 + i * 3] = (u8)v2;
        p[24 + i * 3 + 1] = (u8)(v2 * 7 / 9);
        p[24 + i * 3 + 2] = (u8)v2;
    }
    set16(p);
}

static void koe_layout(void)            /* both buffers: KOEB's window */
{
    kd.cx = 160;
    kd.cy = 100;
    kd.ovon = 0;
    for (int i = 0; i < 2; i++) {
        fb_fill(BLACK324, S324, 255);
        koe_render();
        video_flip();
        bb ^= 1;
    }
    MARS_VDP_SHIFT = 0;
    dk = DK_KOE;
    koe_dirty = 0;
}

/* KOEA's MOVE (KOEA.ASM:819-897) */
static void koea_move(void)
{
    int r = mus_row() & 7;
    if (r == 0 || r == 4)
        ka_patdir = -3;
    ka_scrnrot = (ka_scrnrot + 5) & 1023;
    ka_scrnx = (sint[ka_scrnrot] >> 2) + 160;
    ka_scrny = (sint[(ka_scrnrot + 256) & 1023] >> 2) + 100;
    ka_overrot = (ka_overrot + 7) & 1023;
    ka_overx = (sint[ka_overrot] >> 2) + 160;
    ka_overy = (sint[(ka_overrot + 256) & 1023] >> 2) + 100;
    crtc_col8 = ka_scrnx & ~7;
    crtc_row = ka_scrny;
    if (ka_fc >= 70 * 5 && ++ka_powercnt >= 16) {
        ka_powercnt = 0;
        if (ka_power < 15)
            ka_power++;
    }
    ka_fc++;
}

/* POLYCLIP.ASM, on the asm's words (16-bit, idiv truncates) */

static void clipm(s16 *v1, s16 v2, s16 *w1, s16 w2, s16 wl)
{
    s16 c = W(w2 - *w1);
    if (c)
        *v1 = W(*v1 + W((s32)W(v2 - *v1) * W(wl - *w1) / c));
    *w1 = wl;
}

static int clip_x(void)
{
    int f1 = (cl1.x < 0) | (cl1.x > 319) << 1;
    int f2 = (cl2.x < 0) | (cl2.x > 319) << 1;
    if (f1 & f2)
        return 1;
    if (f1 & 1) clipm(&cl1.y, cl2.y, &cl1.x, cl2.x, 0);
    if (f1 & 2) clipm(&cl1.y, cl2.y, &cl1.x, cl2.x, 319);
    if (f2 & 1) clipm(&cl2.y, cl1.y, &cl2.x, cl1.x, 0);
    if (f2 & 2) clipm(&cl2.y, cl1.y, &cl2.x, cl1.x, 319);
    return 0;
}

static int clip_y(void)
{
    int f1 = (cl1.y < 0) | (cl1.y > 199) << 1;
    int f2 = (cl2.y < 0) | (cl2.y > 199) << 1;
    if (f1 & f2)
        return 1;
    if (f1 & 1) clipm(&cl1.x, cl2.x, &cl1.y, cl2.y, 0);
    if (f1 & 2) clipm(&cl1.x, cl2.x, &cl1.y, cl2.y, 199);
    if (f2 & 1) clipm(&cl2.x, cl1.x, &cl2.y, cl1.y, 0);
    if (f2 & 2) clipm(&cl2.x, cl1.x, &cl2.y, cl1.y, 199);
    return 0;
}

static int pt_eq(pt a, pt b) { return a.x == b.x && a.y == b.y; }

/* clipanypoly cap3 for 4 points: the sides kept, or <= 2 (drawn as
 * nothing: asmbox draws a line and back, or no line) */
static int clip_poly(const pt *in)
{
    pt last = { -32768, -32768 };
    int n = 0;
    for (int i = 0; i < 4; i++) {
        cl1 = in[(i + 3) & 3];
        cl2 = in[i];
        if (clip_y())
            continue;
        if (!pt_eq(cl1, last))
            clipxy2[n++] = last = cl1;
        if (!pt_eq(cl2, last))
            clipxy2[n++] = last = cl2;
    }
    if (pt_eq(clipxy2[0], last))
        n--;
    if (n <= 2)
        return n;
    int m = 0;
    last.x = last.y = -32768;
    for (int i = 0; i < n; i++) {
        cl1 = clipxy2[i ? i - 1 : n - 1];
        cl2 = clipxy2[i];
        if (clip_x())
            continue;
        if (!pt_eq(cl1, last))
            polyxy[m++] = last = cl1;
        if (!pt_eq(cl2, last))
            polyxy[m++] = last = cl2;
    }
    if (pt_eq(polyxy[0], last))
        m--;
    return m;
}

/* one frame's 11 parallelograms (KOE.C:355-370 / 414-429 / 540-555) into
 * a slot: the clipped polygons of 3 or more sides */
static void make_image(s16 *sl, s16 hx, s16 hy, s16 vx, s16 vy, s16 wx, s16 wy)
{
    int np = 0;
    s16 *p = sl + 1;
    for (int c = -10; c < 11; c += 2) {
        s16 cx = W(W(vx * c) * 2), cy = W(W(vy * c) * 2);
        pt v[4];
        v[0].x = W(W(W(W(-hx) - vx) + cx) / 16 + wx);
        v[0].y = W(W(W(W(-hy) - vy) + cy) / 16 + wy);
        v[1].x = W(W(W(W(-hx) + vx) + cx) / 16 + wx);
        v[1].y = W(W(W(W(-hy) + vy) + cy) / 16 + wy);
        v[2].x = W(W(W(hx + vx) + cx) / 16 + wx);
        v[2].y = W(W(W(hy + vy) + cy) / 16 + wy);
        v[3].x = W(W(W(hx - vx) + cx) / 16 + wx);
        v[3].y = W(W(W(hy - vy) + cy) / 16 + wy);
        int m = clip_poly(v);
        if (m < 3)
            continue;
        p[0] = (s16)m;
        for (int i = 0; i < m; i++) {
            p[1 + 2 * i] = polyxy[i].x;
            p[2 + 2 * i] = polyxy[i].y;
        }
        p += 33;
        np++;
    }
    sl[0] = (s16)np;
}

/* KOE.C:34-56 (the frame count it returns is 1: one step). The row is
 * read before the waitb (:39 / :45): in the call of the step before
 * (pre_row, STEP) */
static void waitborder(void)
{
    int a = pre_row;
    if (a != lasta) {
        lasta = a;
        if ((a & 7) == 7)
            curpal = 15;
    }
    set16(paltab + 48 * curpal);
    if (curpal)
        curpal--;
}

/* the doit's frame (after its waitborder): the image into the slot */
static void doit_image(void)
{
    s16 hx, hy, vx, vy;
    hx = W(W(W(sint[(d_rot + 0) & 1023] * 16) * 6) / 5);
    hy = W(sint[(d_rot + 256) & 1023] * 16);
    vx = W(W(sint[(d_rot + 256) & 1023] * 6) / 5);
    vy = sint[(d_rot + 512) & 1023];
    if (doit_n == 1) {
        vx = W(W(vx * d_vm) / 100);
        vy = W(W(vy * d_vm) / 100);
    } else {
        vx = W(W(vx * W(d_vm / 64)) / 100);
        vy = W(W(vy * W(d_vm / 64)) / 100);
    }
    int plane = d_pl == 1 ? 0 : d_pl == 2 ? 1 : d_pl == 4 ? 2 : 3;
    make_image(slot(d_vpage, plane), hx, hy, vx, vy,
               (s16)(doit_n == 3 ? d_wx : 160), (s16)(doit_n == 3 ? d_wy : 100));
    if (doit_n == 1) {                  /* KOE.C:371-378 */
        d_rot = W(d_rot + 2);
        d_vm = W(d_vm + d_vma);
        if (d_vm < 25) {
            d_vm = W(d_vm - d_vma);
            d_vma = W(-d_vma);
        }
        d_vma = W(d_vma - 1);
    } else {                            /* :430-438, :556-566 */
        d_rot = W(d_rot + d_rota / 10);
        d_vm = W(d_vm + d_vma);
        if (d_vm < 0) {
            d_vm = W(d_vm - d_vma);
            d_vma = W(-d_vma);
        }
        d_vma = W(d_vma - 1);
        d_rota = W(d_rota + 1);
    }
    d_shown = d_plv;                    /* CRTC: page plv from the next waitb */
    d_plv = (d_plv + (doit_n == 3 ? 2 : 1)) & 7;
    d_vpage = d_plv;                    /* vram: the next image's page */
    if (!d_plv) {
        d_pl <<= 1;
        if (d_pl > 15)
            d_pl = 1;
    }
}

static void doit_start(int n)           /* doit1/2/3 up to their waitborder */
{
    doit_n = n;
    d_pre = 1;
    d_count = n == 1 ? 70 * 6 : n == 2 ? 70 * 12 : 70 * 14;
    d_rot = n == 2 ? 50 : 45;
    d_rota = 10;
    d_rot2 = 0;
    d_vm = n == 1 ? 50 : 100 * 64;
    d_vma = 0;
    d_xpos = 320;
    d_xposa = 0;
    d_repeat = 1;
}

/* doit3's loop top (KOE.C:495-526) up to its waitborder; 0: the loop ends */
static int doit3_top(void)
{
    if (d_count <= 0)
        return 0;
    if (mframe() > 2520) {
        if (d_xpos != 0)
            d_xpos = 0;
        else
            return 0;
    }
    if (d_count < 333) {
        while (d_repeat--) {
            d_xpos -= d_xposa / 4;
            if (d_xpos < 0)
                d_xpos = 0;
            else
                d_xposa++;
        }
        if (d_xpos == 0)
            return 0;
    }
    if (d_rot2 < 32) {
        d_wx = sint[(d_rot2 + 0) & 1023] * d_rot2 / 8 + 160;
        d_wy = sint[(d_rot2 + 256) & 1023] * d_rot2 / 8 + 100;
    } else {
        d_wx = sint[(d_rot2 + 0) & 1023] / 4 + 160;
        d_wy = sint[(d_rot2 + 256) & 1023] / 4 + 100;
    }
    d_rot2 += 17;
    return 1;
}

/* KOE.C:588-612: mode 13h, inittwk, both buffers: the picture in the
 * right half of 640-byte rows, the window at 0; palette 0 */
static void troll_start(void)
{
    for (int i = 0; i < 768; i++)
        demo_dac[i] = 0;
    dac_now();
    troll = demo_data(DATA_TROLL, 0);
    const u32 *px = (const u32 *)(troll + 768);
    for (int i = 0; i < 2; i++) {
        fb_fill(IMG_BYTE, 200 * S640 + 352, 0);
        for (int y = 0; y < IMG_H; y++) {
            volatile u32 *d = (volatile u32 *)(FBB + ROW640(y) + 320);
            for (int x = 0; x < IMG_W / 4; x++)
                d[x] = px[y * (IMG_W / 4) + x];
        }
        lines640(0);
        video_flip();
        bb ^= 1;
    }
    MARS_VDP_SHIFT = 0;
    troll_x = ts_x[0] = ts_x[1] = 0;
    dk = DK_TROLL;
}

/* setpalarea(p, 0, 256): 512 bytes (KOEA.ASM:1040-1062) */
static void troll_palette(int add)
{
    for (int i = 0; i < 512; i++) {
        int c = troll[i] + add;
        demo_dac[i] = (u8)(c > 63 ? 63 : c);
    }
    pal_dirty |= 2;
}

void techno_init(void)
{
    {
        u32 *z = (u32 *)&TS;
        for (u32 i = 0; i < sizeof(struct techno_state) / 4; i++)
            z[i] = 0;
    }
    make_tables();
    make_koe();
#if defined(__sh__) || defined(__SH2__)
    {
        u32 n = (u32)(_techno_hot_end - _techno_hot_start);
        if (n <= CODE_MAX) {            /* run from SDRAM (see the top) */
            u32 *d = (u32 *)(WB + CODE_OFF);
            const u32 *s = (const u32 *)_techno_hot_start;
            for (u32 i = 0; i < (n + 3) / 4; i++)
                d[i] = s[i];
            cache_purge();
            koe_unit_p = (void (*)(u32))(WB + CODE_OFF +
                                         ((u8 *)koe_unit - _techno_hot_start));
            doit_unit_p = (void (*)(u32))(WB + CODE_OFF +
                                          ((u8 *)doit_unit - _techno_hot_start));
        } else {
            koe_unit_p = koe_unit;
            doit_unit_p = doit_unit;
        }
    }
#else
    koe_unit_p = koe_unit;
    doit_unit_p = doit_unit;
#endif
    phase = T_WAIT;
    waited = 0;
    dk = DK_NONE;
    flip_pending = pal_dirty = pend_pal = 0;
    bb = 0;
    curpal = 0;
    lasta = 0;
#ifdef PART_PROF
    t_max = n_over = 0;
#endif
}

/* a music wait passed: if it had to wait, one step now (as BEGLOGO) */
#define PASSED() do { if (waited) { waited = 0; left = 1; } } while (0)
#define WAIT_FAIL() do { waited = 1; goto out; } while (0)
/* one waitb: the step before it ends here (the music row then: pre_row) */
#define STEP() do {                                                             if (need_row) {                                                             pre_row = mus_row();                                                    need_row = 0;                                                       }                                                                       if (!left)                                                                  goto out;                                                           left--;                                                                 need_row = 1;                                                       } while (0)

/* the code after a band's last flash, up to the next waitb */
static void band_start(void)            /* KOE.C:283-299 */
{
    w_zy = 0;
    w_zya = 0;
    w_a = 256;
    int zly = w_zy;
    w_zya++;
    w_zy += w_zya;
    (void)zly;
    wzy = w_zy > IMG_H ? IMG_H : w_zy;
    phase = T_WIPE;
}

int techno_frame(u32 s)
{
#ifdef TECHNO_DIAG
    if (dk == DK_KOE) {         /* the interference: calls (1 a VBlank) */
        koed[0]++;
        if (s >= 2)
            koed[1]++;
        if (s > koed[2])
            koed[2] = s;
    }
#endif
    apply_pending();
    if (phase == T_DONE)
        return 1;
    u32 left = s;
    for (;;) {
        switch (phase) {
        case T_WAIT:                    /* KOE.C:213 */
            if (!demo_first && demo_musplus() < -4)
                WAIT_FAIL();
            PASSED();
            t0 = SHARED->s_tick_count;
            phase = T_RESET;
            sub = 0;
            break;
        case T_RESET:                   /* resetmode13's two waitbs */
            STEP();
            if (++sub == 1) {
                for (int i = 0; i < 768; i++)
                    demo_dac[i] = 0;
                dac_now();
                koe_layout();
            } else {                    /* init_interference: KOEB */
                kb_pal = 0;
                kb_fader = 0;
                kb_fc = 0;
                phase = T_KOEB;
            }
            break;
        case T_KOEB:                    /* KOEB.ASM:406-606 */
            STEP();
            kb_pal -= 3;                /* patdir -3 */
            if (kb_pal < 0)
                kb_pal = 8 * 3 - 3;
            if (kb_pal >= 8 * 3)
                kb_pal = 0;
            kb_fader += 2;
            if (kb_fader >= 512)
                kb_fader = 512;
            koeb_palette();
            crtc_col8 = 160;            /* MOVE: (160, 100) */
            crtc_row = 100;
            if (++kb_fc == 256) {       /* KOEA: initinterference */
                ka_pal = ka_patdir = ka_sinurot = ka_scrnrot = 0;
                ka_overrot = 211;
                ka_scrnx = ka_scrny = ka_overx = ka_overy = 0;
                ka_power = ka_powercnt = ka_fc = 0;
                pel = 0;
                phase = T_KOEA;
            }
            break;
        case T_KOEA:                    /* KOEA.ASM:748-909 */
            STEP();
            lat_col8 = crtc_col8;
            lat_row = crtc_row;
            pel = ka_scrnx & 7;         /* scrnposl */
            ka_pal += ka_patdir;
            if (ka_pal < 0)
                ka_pal = 8 * 3 - 3;
            if (ka_pal >= 8 * 3)
                ka_pal = 0;
            koea_palette();
            ka_sinurot = (ka_sinurot + 7 * 2) & 2047;
            kd.cx = lat_col8 + pel;
            kd.cy = lat_row;
            kd.ox = ka_scrnx;
            kd.oy = ka_scrny;
            kd.overx = ka_overx;
            kd.overy = ka_overy;
            kd.sinurot = ka_sinurot;
            kd.power = ka_power;
            kd.ovon = 1;
            koe_dirty = 1;
            koea_move();
            if (mframe() >= 925) {      /* :900-904; KOE.C:224 flash(-1) */
                for (int i = 0; i < 48; i++)
                    fl_base[i] = demo_dac[i];
                fl_i = 0;
                fl_from_koea = 1;
                phase = T_FLASH;
            }
            break;
        case T_FLASH: {                 /* flash(32 / 64 / 192 / 256) */
            static const s16 fl[4] = { 32, 64, 192, 256 };
            STEP();
            if (fl_from_koea && fl_i == 0) {
                lat_col8 = crtc_col8;   /* the last MOVE's window */
                lat_row = crtc_row;
                kd.cx = lat_col8 + pel;
                kd.cy = lat_row;
                koe_dirty = 1;
            }
            flash_set(fl[fl_i]);
            if (++fl_i < 4)
                break;
            if (fl_from_koea) {         /* KOE.C:230-273 */
                dk = DK_PLAIN;
                ps_ok[0] = ps_ok[1] = 0;
                wb = 0;
                wzy = 0;
                for (int a = 0; a < 16; a++) {
                    fl_base[a * 3] = (u8)(a * 6 / 2);
                    fl_base[a * 3 + 1] = (u8)(a * 7 / 2);
                    fl_base[a * 3 + 2] = (u8)(a * 8 / 2);
                }
                phase = T_MUS3;
            } else if (++wb < 4) {      /* next band */
                wzy = 0;
                band_start();
            } else {                    /* KOE.C:317-330: doit1 */
                wb = 4;
                wzy = 0;
                doit_start(1);
                for (int i = 0; i < 32; i++)
                    slot(i >> 2, i & 3)[0] = 0;
                {                       /* doit_unit leaves them 0 */
                    u32 *z = (u32 *)(WB + TU_OFF);
                    for (int i = 0; i < 2 * UROWS * 320 / 4; i++)
                        z[i] = 0;
                }
                phase = T_DOIT;
            }
            break;
        }
        case T_MUS3:                    /* KOE.C:275 */
            if (demo_musplus() < -3)
                WAIT_FAIL();
            PASSED();
            r7_target = 0xFFFFFFFF;
            r7_next = 0;
            phase = T_ROW7;
            break;
        case T_ROW7:                    /* KOE.C:277-281, 303-307 */
            if (r7_target == 0xFFFFFFFF) {
                u32 p = demo_mus_pos();
                r7_target = p | 7;
            }
            if (demo_mus_pos() < r7_target)
                WAIT_FAIL();
            PASSED();
            if (r7_next == 0) {
                band_start();
            } else {                    /* flash(-1): the palette now */
                for (int i = 0; i < 48; i++)
                    fl_base[i] = demo_dac[i];
                fl_i = 0;
                fl_from_koea = 0;
                phase = T_FLASH;
            }
            break;
        case T_WIPE:                    /* KOE.C:288-301 */
            STEP();
            flash_set(w_a >= 0 ? w_a : 0);
            w_a -= 32;
            if (w_a > -400) {
                w_zya++;
                w_zy += w_zya;
                wzy = w_zy > IMG_H ? IMG_H : w_zy;
            } else {
                r7_target = 0xFFFFFFFF;
                r7_next = 1;
                phase = T_ROW7;
            }
            break;
        case T_DOIT:
            if (d_pre) {                /* the waitborder before the loop */
                STEP();
                waitborder();
                d_pre = 0;
                if (doit_n < 3) {
                    /* plv = 0, pl = 1; vram is still the page after the
                     * last one written: doit1 page 0 (KOE.C:27), doit2 the
                     * page doit1 left (420 frames: page 4), so doit2's
                     * first image goes there (KOE.C:444, 450-451) */
                    if (doit_n == 1) {
                        d_shown = 0;
                        d_vpage = 0;
                    }
                    d_plv = 0;
                    d_pl = 1;
                    disp_page = d_shown;
                    disp_xpos = 320;
                    dk = DK_DOIT;
                    doit_dirty = 1;
                } else {                /* KOE.C:470-492 */
                    for (int i = 0; i < 48; i++)
                        demo_dac[i] = 0;
                    pal_dirty |= 1;
                    for (int i = 0; i < 32; i++)
                        slot(i >> 2, i & 3)[0] = 0;
                    d_plv = 0;
                    d_pl = 1;
                    d_shown = 0;
                    d_vpage = 0;                /* :491 vram = page 0 + 40 */
                    if (!doit3_top()) {
                        troll_start();
                        sub = 0;
                        phase = T_TLOAD;
                    }
                }
                break;
            }
            if (doit_n < 3) {
                if (d_count <= 0) {
                    doit_start(doit_n + 1);
                    break;
                }
                STEP();
                d_count--;
                waitborder();
                disp_page = d_shown;
                disp_xpos = 320;
                doit_dirty = 1;
                doit_image();
                break;
            }
            STEP();                     /* doit3 */
            d_repeat = 1;
            d_count -= d_repeat;
            waitborder();
            disp_page = d_shown;
            disp_xpos = d_xpos;
            doit_dirty = 1;
            doit_image();
            if (!doit3_top()) {         /* KOE.C:588-612 */
                troll_start();
                sub = 0;
                phase = T_TLOAD;
            }
            break;
        case T_TLOAD:                   /* the waitbs while loading */
            STEP();
            if (++sub == 4) {           /* :635-636 */
                troll_palette(0);
                phase = T_TPOS;
            }
            break;
        case T_TPOS:                    /* :638-648: past 35:48 */
            if (demo_mus_pos() <= (35u << 8 | 48))
                WAIT_FAIL();
            PASSED();
            tr_count = 300;
            tr_xposa = 0;
            d_xpos = 0;
            if (d_xpos == 320) {        /* (:653) */
                phase = T_RIPPLE;
            } else {
                d_xpos += tr_xposa / 4;
                if (d_xpos > 320)
                    d_xpos = 320;
                else
                    tr_xposa++;
                phase = T_SLIDE;
            }
            break;
        case T_SLIDE:                   /* :651-673 */
            STEP();
            troll_x = d_xpos;
            tr_count--;
            if (tr_count > 0 && d_xpos != 320) {
                d_xpos += tr_xposa / 4;
                if (d_xpos > 320)
                    d_xpos = 320;
                else
                    tr_xposa++;
                break;
            }
            tr_count = 50;              /* :674-681 */
            tr_c = 0;
            tr_ripple = 0;
            tr_ripplep = 8;
            phase = T_RIPPLE;
            goto ripple_top;
        case T_RIPPLE:
            STEP();
            troll_x = d_xpos;
            tr_count--;
            if (tr_c < 16) {            /* :698-702 */
                troll_palette(45 - tr_c * 3);
                tr_c++;
            }
        ripple_top:
            if (tr_count > 0) {
                if (tr_ripplep > 1023)
                    tr_ripplep = 1024;
                else
                    tr_ripplep = tr_ripplep * 5 / 4;
                d_xpos = 320 + sint[tr_ripple & 1023] / tr_ripplep;
                tr_ripple = W(tr_ripple + tr_ripplep + 100);
                break;
            }
            troll_palette(0);           /* :704-705 */
            tr_count = 420;
            d_xpos = 320;
            phase = T_HOLD;
            goto hold_top;
        case T_HOLD:                    /* :706-726 */
            STEP();
            troll_x = d_xpos;
            tr_count--;
        hold_top:
            if (tr_count > 0) {
                int a = demo_musplus();
                if (!(a > -6 && a < 16))
                    break;
            }
            phase = T_DONE;
            break;
        default:
            goto out;
        }
    }
out:
    present();
    if (phase == T_DONE) {
        apply_pending();
        return 1;
    }
    return 0;
}
