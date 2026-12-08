/*
 * PLZPART: the plasma (three drops and palettes), then the texture mapped
 * cube. Original: reference/SecondReality/PLZPART (MAIN.C, PLZ.C, ASMYT.ASM,
 * COPPER.ASM, VECT.C, PLZFILL.C, PLZA.ASM, SPLINE.ASM, TWEAK.ASM =
 * PLZPART.EXE). C++ version: Parts/PLZ/PLZ.cpp ("C++:").
 *
 * ---- Plasma (PLZ.C plz, ASMYT.ASM, COPPER.ASM) ----
 *
 * Screen (TWEAK.ASM tw_opengraph2): unchained 256 colours, 400 lines, 96
 * bytes (384 pixels) a row; PLZ.C:113-129 draws rows 0..279 with
 * plzline, 84 groups of 4 pixels a row. Group g (0..83) of row y with
 * parameters c1..c4 (ASMYT.ASM:39-61 with setplzparas :87-106):
 *   v = psini[c1 + 8g + lsini16[c2 + 320 - 4g + y]]
 *     + psini[c3 + 320 - 4g + lsini4[c4 + 16g + y] + 2y]     (8 bits)
 * Planes 1, 3 get k1..k4 on even rows, l1..l4 on odd rows; planes 0, 2 the
 * other way round (PLZ.C:108-129, map mask 0Ah / 05h): pixel 4g + p of row
 * y is the k value when (p & 1) != (y & 1), else the l value.
 *
 * Shown (COPPER.ASM): rows from line LC + 1 on (line compare, 400-line
 * units), colour 0 above. Every retrace copper2 does pompota (:126-143:
 * LC 60 with pel pan 4, or LC 61 with pel pan 0, by turns), moveplz
 * (:147-173, k and l move) and do_drop (:189-268); copper1 (:67-84) at the
 * end of the display sets the pel pan the copper2 before chose. So the
 * screen alternates between (LC 60, pan 0) and (LC 61, pan 4): the odd
 * rows, then the even rows 2 pixels to the left (pel pan 4 = 2 pixels in
 * 256 colours). During the fades do_drop keeps LC at 60 and only the pan
 * alternates.
 *
 * Here (user decision 2026-12-06, "plasma A"): the same alternation, one
 * step per displayed frame (pompota once a VBlank; moveplz and do_drop
 * once per 70 Hz frame, sh/demo.c). 32X line j (0..199) is 400-line line
 * 2j: row r = 2j - LC - 1, pixel X is pixel X + pan / 2 of the row. Only
 * those rows are made, each frame, into lines j0..j1 - 1; the other lines
 * point to the black line (colour 0, line table). The rows of one frame
 * have one parity, so a 4-pixel group is [A, B, A, B] (A = the value of
 * the even planes), at X = 4g (pan 0) or X = 4g - 2 (pan 4). Shared by the
 * two SH2s by groups (columns: the tables are read along the column, row
 * by row, which keeps them in the cache).
 *
 * do_drop: cop_drop counts up each step; 1..64: LC = dtau[cop_drop] (the
 * plasma drops off the bottom); 65: LC 400, k and l from inittable
 * (initpparas); 66..96 and 128..255: LC 60, fadepal += pals[curpal - 1]
 * (16-bit add of hi.lo bytes) and the palette = fadepal's hi bytes (DAC: 6
 * bits); 97..127 and 256: stop. PLZ.C plz: cop_drop 128 at the start (the
 * white fade, pals[0] = (v - 63) * 2 from 0), then at the music frames of
 * timetable: hi bytes 0, cop_drop 1, the next palette.
 *
 * Palette: copper2 uploads cop_pal at its start, so a frame shows the
 * palette of the step before; here the DAC as the last step of a call
 * left it, uploaded with the frame (after its flip).
 *
 * ---- Cube (VECT.C vect, PLZFILL.C, PLZA.ASM) ----
 *
 * Screen (tw_opengraph): 640-pixel rows (160 bytes), each row 3 of the 400
 * lines (134 rows), 3 pages (VECT.C swappage); the shown part starts at
 * byte 40 (pixel 160). Page n is drawn with x + 2 when n is odd and shown
 * with pel pan 4 (2 pixels), so it is at the same place with the 4-pixel
 * cells 2 pixels over ("cube A": as here, by turns).
 *
 * do_poly / do_block (PLZFILL.C:82-176, PLZA.ASM:59-259) as the original:
 * the edges in 16.16 from the top vertex; a row's bytes between xx2 (left)
 * and xx1 (right): the inner bytes (all 4 planes) from right to left with
 * the original's texture stepping (addx, addy = difference / (bytes - 1),
 * the carries of the asm's ebx / ecx), the end bytes with start_mask /
 * end_mask; texel = kuva[bx + dist[bx]] (dist1 from row dd = frames + 1).
 * C++: its own left-anchored stepping; the original is followed.
 *
 * Clearing (PLZFILL.C:178-185 clear, PLZA.ASM:293-372 do_clear): after
 * drawing, the page's old rows (clrtau of 3 pages ago) are cleared outside
 * the new rows' [left, right]. As the faces of the cube meet at shared
 * edges (the same edge values from the same vertex), each row's new pixels
 * fill [left, right], and the page is the new faces only. Here (2 frame
 * buffers): the faces go straight into the back buffer's rows, then the
 * cells of the buffer's old rows outside the new [left, right] are zeroed
 * (cube_unit), which gives the same pixels (host check of all frames).
 * The inner cells are drawn by tstep_pairs (SH-2 code; PLZ_SELFTEST
 * compares it with the C steps). (C++: clrtau of the page before, -1.)
 *
 * Time: 70 Hz frames from sh/demo.c (70/60 a VBlank). The cube's frames
 * += the 70 Hz frames of the call (VECT.C:122).
 *
 * Differences of the original and the C++ version (both noted at their
 * place): the end of the plasma (original: curpal == 5, C++ 4: C++
 * followed as the release), getspl's rounding (original followed), the
 * start of k / l (C++ followed: the original's moved from init_copper on,
 * for a time that depends on the PC).
 *
 * Music waits ("reached or passed", AGENTS.md): PLZ.C:80 musplus >= 0;
 * VECT.C:116 musplus >= 13; :119-120 end at -4..-1.
 */
#include "demo.h"
#include "video.h"
#include "work.h"
#include "job.h"
#include "split.h"
#include "shared.h"
#ifdef PART_PROF
#include "frt.h"
#include "text.h"
#endif

#define DATA_PSINI    29        /* PSINI.INC 16384 bytes */
#define DATA_LSINI4   30        /* LSINI4.INC 8192 s16 */
#define DATA_LSINI16  31        /* LSINI16.INC 8192 s16 */
#define DATA_PTAU     32        /* PTAU.PRE 129 bytes */
#define DATA_SINIT    33        /* SINIT.INC as 1287 s16 */
#define DATA_SPLINE   34        /* SPLINE.INC 1024 s16 */
#define DATA_BUU      35        /* RATA.INC 136 x 8 s16 */
#define DATA_KUVA     36        /* kuva1 256 x 64, dist1 rows 128 */

#define MAXY          280       /* PLZ.C:23 */
#define PLZ_COLS      81        /* groups 0..80 reach X 319 with pan 4 */

/* the cube's rows in the frame buffer: VGA pixels 160..483 of a row (shown
 * 160..479, or 162..481 with the pan), after the measurement overlay's
 * lines (PART_PROF: image lines 2..55 show the text) */
#define CUBE_ROWS     134       /* PLZA.ASM:76 */
#define CUBE_X0       160
#define CUBE_W        324
#define CUBE_BYTE     (IMG_BYTE + 56 * IMG_W)
#define CUBE_ROW(r)   ((volatile u8 *)0x24000000 + CUBE_BYTE + (u32)(r) * CUBE_W)

/* ---- tables (part_work) ---- */

static u8 *wk;
static const s8 *psini;                 /* plasma: values 2..125 */
/* lsini4 / lsini16 by index parity: [p][j] = lsini[2j + p]. A column
 * reads every second entry (rows r0, r0 + 2, ...), so its reads are
 * consecutive in one half: half the cache lines of the plain table
 * (user decision 2026-12-06, hardware p10diag: the plasma's time was the
 * table reads, not the frame buffer: F 12810 / S 12315 average) */
static const s16 *lsini4p[2], *lsini16p[2];
static s16 (*pals)[768];                /* PLZ.C:56 pals[0..4] */
static const u8 *kuva;                  /* cube: kuva1 (+ 64 / + 128) */
static const s8 *distrow;               /* dist1 row values */

static const s16 *sinit, *spline, *buu;
static u8 ptau[256];

#ifdef PART_PROF
static u16 t_draw, t_max, t_plz, t_cube, n_over;
#endif

/* PLZ_DIAG (hardware measurement build, with PART_PROF): every 64 shown
 * frames the drawing goes by turns to the frame buffer (F) or to the same
 * offsets in SDRAM (S: part_work + 64 KB, not shown), the same code. The
 * overlay's lines 2 / 3: F / S, the scene's average and maximum draw time
 * and the master's average units. F - S apart is what the frame buffer
 * writes cost.
 * The cube draws to the frame buffer; every 64 shown frames its cells go
 * by turns (cj.cm) 0 as they are, 1 the rows' setup and the clearing (no
 * steps, no end cells), 2 the setup only, 3 nothing (cube_unit returns:
 * the job's own cost); wrong pictures in 1-3. Line 2: R and ways 0-3, the
 * master's own units' time (U, as dg_tb - dg_ta) per 1000 kept cells of
 * the frame (both CPUs' cells); line 3: U and ways 0-3, U's average.
 * Hardware 2026-12-06 (R of 0-3): 0, no texel read, no store, neither:
 * 1120 887 939 816; 0, setup only, no steps off the right, neither: 1059
 * 336 972 796; the same after hw_div: 992 327 939 801. */
#ifdef PLZ_DIAG
static u32 dg_shown, dg_sum[4], dg_n[4], dg_max[4], dg_mu[4], dg_ck[4], dg_units;
static int dg_scene;
static u16 dg_ta, dg_tb, dg_tc;
#define DG_FRT(v) ((v) = frt_read())
#define DG_MODE() ((int)(dg_shown >> 6) & 1)
#define DG_DX()   (DG_MODE() ? (u32)wk + 65536 - 0x24000000u : 0)
#define DG_CM()   ((u32)(dg_shown >> 6) & 3)
#define DG_UNIT() (dg_units++)
#else
#define DG_FRT(v) ((void)0)
#define DG_UNIT() ((void)0)
#endif

enum { P_WAIT, P_PLZ, P_PLZ_END1, P_PLZ_END2, P_VWAIT, P_VECT, P_DONE };
static int phase, armed, flip_pending, pal_pending, want_flip, steps_first;

/* ---- palette ---- */

static u16 pal16[256];

/* demo_dac (the DAC now) to the 32X, with the frame (after its flip) */
static void dac_upload(void)
{
    for (int i = 0; i < 256; i++) {
        const u8 *c = &demo_dac[i * 3];
        /* the DAC uses 6 bits; demo_dac_upload's >> 1 to 5 */
        pal16[i] = (u16)(((c[0] & 63) >> 1) | ((c[1] & 63) >> 1) << 5
                         | ((c[2] & 63) >> 1) << 10);
    }
    video_set_palette(pal16, 0, 256);
#ifdef PART_PROF
    {
        static const u16 tp[2] = { COLOR(31, 0, 0), COLOR(0, 0, 8) };
        video_set_palette(tp, PAL_TEXT_FG, 2);
    }
#endif
}

/* ---- plasma state (COPPER.ASM, PLZ.C) ---- */

static s16 k[4], l[4], ik[4], il[4];    /* k1..k4, l1..l4 (16-bit ints) */
static u16 cop_drop;
static int cop_plz, lc, cop_scrl, scrl_shown, do_pal;
static u8 pompi;
static const u8 *cop_pal;
static const s16 *cop_fadepal;
static u8 fadepal[768 * 2];             /* hi bytes, then lo bytes */
static int curpal, ttptr;
static u32 mframe0;

static const s16 timetable[10] = {      /* PLZ.C:58 */
    64 * 6 * 2 - 45, 64 * 6 * 4 - 45, 64 * 6 * 5 - 45, 64 * 6 * 6 - 45,
    64 * 6 * 7 + 90, 0
};
static const s16 inittable[10][8] = {   /* PLZ.C:67-72 */
    {1000, 2000, 3000, 4000, 3500, 2300, 3900, 3670},
    {1000, 2000, 4000, 4000, 1500, 2300, 3900, 1670},
    {3500, 1000, 3000, 1000, 3500, 3300, 2900, 2670},
    {1000, 2000, 3000, 4000, 3500, 2300, 3900, 3670},
    {1000, 2000, 3000, 4000, 3500, 2300, 3900, 3670},
    {1000, 2000, 3000, 4000, 3500, 2300, 3900, 3670}
};

/* the palette work of the copper steps and of PLZ.C:93, in their order,
 * done after the frame's job is posted, while the slave starts on it (it
 * does not change the drawing; 2026-12-06 ares: the white fade over 12000
 * counts with it before the job) */
enum { OP_UPLOAD, OP_ADD, OP_CLEAR };
#define PAL_OPS 16
static struct { u8 op; const void *src; } pq[PAL_OPS];
static int npq;

static void pal_ops(void)
{
    for (int q = 0; q < npq; q++) {
        if (pq[q].op == OP_UPLOAD) {    /* copper2: rep outsb of cop_pal */
            const u8 *p = pq[q].src;
            for (int i = 0; i < 768; i++)
                demo_dac[i] = p[i];
            pal_pending = 1;
        } else if (pq[q].op == OP_ADD) {
            /* do_drop :238-252: hi.lo += the palette's word */
            const s16 *fp = pq[q].src;
            for (int i = 0; i < 768; i++) {
                u32 v = ((u32)fadepal[i] << 8 | fadepal[768 + i]) + (u16)fp[i];
                fadepal[768 + i] = (u8)v;
                fadepal[i] = (u8)(v >> 8);
            }
        } else {                        /* PLZ.C:93 memset(fadepal, 0, 768) */
            for (int i = 0; i < 768; i++)
                fadepal[i] = 0;
        }
    }
    npq = 0;
}

static void pal_op(int op, const void *src)
{
    if (npq == PAL_OPS)
        pal_ops();
    pq[npq].op = (u8)op;
    pq[npq].src = src;
    npq++;
}

static int dtau(int c)                  /* COPPER.ASM:175-181 */
{
    return c * c / 4 * 43 / 128 + 60;
}

static void initpparas(void)            /* COPPER.ASM:270-297 */
{
    for (int i = 0; i < 4; i++) {
        l[i] = il[i];
        k[i] = ik[i];
    }
}

static void pompota(void)               /* COPPER.ASM:126-143 */
{
    cop_scrl = 4;
    lc = 60;
    pompi++;
    if (pompi & 1) {
        cop_scrl = 0;
        lc = 61;
    }
}

static void moveplz(void)               /* COPPER.ASM:147-173 */
{
    static const s16 dk[4] = { -3, -2, 1, 2 }, dl[4] = { -1, -2, 2, 3 };
    for (int i = 0; i < 4; i++) {
        k[i] = (s16)((k[i] + dk[i]) & 4095);
        l[i] = (s16)((l[i] + dl[i]) & 4095);
    }
}

static void do_drop(void)               /* COPPER.ASM:189-268 */
{
    cop_drop++;
    if (cop_drop <= 64) {
        lc = dtau(cop_drop);
        return;
    }
    if (cop_drop >= 256 || (cop_drop < 128 && cop_drop > 64 + 32)) {
        cop_drop = 0;
        return;
    }
    cop_pal = fadepal;
    do_pal = 1;
    if (cop_drop == 65) {
        lc = 400;                       /* 9018h, 1f07h: 190h */
        initpparas();
        return;
    }
    lc = 60;
    pal_op(OP_ADD, cop_fadepal);
}

/* copper2 (COPPER.ASM:86-116) for one 70 Hz frame; pompota at the first
 * of a call only (one alternation per shown frame) */
static void copper2(int first)
{
    if (do_pal) {
        pal_op(OP_UPLOAD, cop_pal);
        do_pal = 0;
    }
    if (cop_plz) {
        if (first) {
            scrl_shown = cop_scrl;      /* copper1 sets the pan chosen before */
            pompota();
        }
        moveplz();
    }
    if (cop_drop)
        do_drop();
}

static void init_plz(void)              /* PLZ.C:136-230 */
{
    for (int a = 0; a < 5; a++)
        for (int i = 0; i < 768; i++)
            pals[a][i] = 0;
    s16 *p = &pals[0][3];               /* RGB */
    for (int a = 1; a < 64; a++) { *p++ = ptau[a]; *p++ = ptau[0]; *p++ = ptau[0]; }
    for (int a = 0; a < 64; a++) { *p++ = ptau[63 - a]; *p++ = ptau[0]; *p++ = ptau[0]; }
    for (int a = 0; a < 64; a++) { *p++ = ptau[0]; *p++ = ptau[0]; *p++ = ptau[a]; }
    for (int a = 0; a < 64; a++) { *p++ = ptau[a]; *p++ = ptau[0]; *p++ = ptau[63 - a]; }
    p = &pals[1][3];                    /* RB-black */
    for (int a = 1; a < 64; a++) { *p++ = ptau[a]; *p++ = ptau[0]; *p++ = ptau[0]; }
    for (int a = 0; a < 64; a++) { *p++ = ptau[63 - a]; *p++ = ptau[0]; *p++ = ptau[a]; }
    for (int a = 0; a < 64; a++) { *p++ = ptau[0]; *p++ = ptau[a]; *p++ = ptau[63 - a]; }
    for (int a = 0; a < 64; a++) { *p++ = ptau[a]; *p++ = ptau[63]; *p++ = ptau[a]; }
    p = &pals[3][3];                    /* RB-white */
    for (int a = 1; a < 64; a++) { *p++ = ptau[a]; *p++ = ptau[0]; *p++ = ptau[0]; }
    for (int a = 0; a < 64; a++) { *p++ = ptau[63]; *p++ = ptau[a]; *p++ = ptau[a]; }
    for (int a = 0; a < 64; a++) { *p++ = ptau[63 - a]; *p++ = ptau[63 - a]; *p++ = ptau[63]; }
    for (int a = 0; a < 64; a++) { *p++ = ptau[0]; *p++ = ptau[0]; *p++ = ptau[63]; }
    p = &pals[2][3];                    /* white */
    for (int a = 1; a < 64; a++) { *p++ = ptau[0] / 2; *p++ = ptau[0] / 2; *p++ = ptau[0] / 2; }
    for (int a = 0; a < 64; a++) { *p++ = ptau[a] / 2; *p++ = ptau[a] / 2; *p++ = ptau[a] / 2; }
    for (int a = 0; a < 64; a++) { *p++ = ptau[63 - a] / 2; *p++ = ptau[63 - a] / 2; *p++ = ptau[63 - a] / 2; }
    for (int a = 0; a < 64; a++) { *p++ = ptau[0] / 2; *p++ = ptau[0] / 2; *p++ = ptau[0] / 2; }
    p = &pals[4][3];                    /* white II */
    for (int a = 1; a < 75; a++) {
        s16 v = ptau[63 - a * 64 / 75];
        *p++ = v; *p++ = v; *p++ = v;
    }
    for (int a = 0; a < 106; a++) { *p++ = 0; *p++ = 0; *p++ = 0; }
    for (int a = 0; a < 75; a++) {
        s16 v = ptau[a * 64 / 75];
        *p++ = (s16)(v * 8 / 10); *p++ = (s16)(v * 9 / 10); *p++ = v;
    }
    for (int i = 0; i < 768; i++)
        pals[0][i] = (s16)((pals[0][i] - 63) * 2);
    for (int a = 1; a < 5; a++)
        for (int i = 0; i < 768; i++)
            pals[a][i] = (s16)(pals[a][i] * 8);
}

/* ---- plasma drawing ---- */

/* the frame's job, read by the slave too (written before split_post) */
static struct {
    s16 a[4], b[4];             /* parameters of the even (A) / odd planes */
    int j0, n, r0, pan;         /* lines j0..j0 + n - 1 from row r0; pan 0 / 2 */
    u32 dx;                     /* PLZ_DIAG: frame buffer -> SDRAM, else 0 */
} pj;

#ifdef PLZ_SELFTEST
/* the SH-2 code against the C (cache-through counters: both CPUs draw) */
static u32 st_bad, st_pairs;
#define ST_BAD   (*(volatile u32 *)((u32)&st_bad | 0x20000000))
#define ST_PAIRS (*(volatile u32 *)((u32)&st_pairs | 0x20000000))
#endif

#if defined(__sh__) || defined(__SH2__)
/* sh/plz_col.S */
typedef struct {
    const s16 *a16, *a4;
    const s8 *a1, *a2;
    const s16 *b16, *b4;
    const s8 *b1, *b2;
    volatile void *d;
    u32 n, pan;
} plz_col_args;
void plz_col_asm(const plz_col_args *a);
#endif

/* column g of the frame, its rows i0..i1 - 1 (rows r0 + 2i into lines
 * j0 + i). Columns with both halves on screen go to sh/plz_col.S (the
 * same steps; hardware p10diag 2026-12-06: the plasma's time is these
 * rows, F 9855 average after the table split) */
static RAMCODE void plz_col(u32 g, int i0, int i1)
{
    int s16i = pj.a[1] + 320 - 4 * (int)g + pj.r0 + 2 * i0;
    int s4i = pj.a[3] + 16 * (int)g + pj.r0 + 2 * i0;
    int t16i = pj.b[1] + 320 - 4 * (int)g + pj.r0 + 2 * i0;
    int t4i = pj.b[3] + 16 * (int)g + pj.r0 + 2 * i0;
    const s16 *a16 = lsini16p[s16i & 1] + (s16i >> 1);
    const s16 *a4 = lsini4p[s4i & 1] + (s4i >> 1);
    const s8 *a1 = psini + pj.a[0] + 8 * (int)g;
    const s8 *a2 = psini + pj.a[2] + 320 - 4 * (int)g + 2 * pj.r0 + 4 * i0;
    const s16 *b16 = lsini16p[t16i & 1] + (t16i >> 1);
    const s16 *b4 = lsini4p[t4i & 1] + (t4i >> 1);
    const s8 *b1 = psini + pj.b[0] + 8 * (int)g;
    const s8 *b2 = psini + pj.b[2] + 320 - 4 * (int)g + 2 * pj.r0 + 4 * i0;
    int n = i1 - i0;
#if defined(__sh__) || defined(__SH2__)
    if (n > 0 && (pj.pan ? g >= 1 && g <= 79 : g < 80)) {
        plz_col_args ar;
        ar.a16 = a16; ar.a4 = a4; ar.a1 = a1; ar.a2 = a2;
        ar.b16 = b16; ar.b4 = b4; ar.b1 = b1; ar.b2 = b2;
        ar.d = pj.pan ? (volatile void *)(IMG_LINE(pj.j0 + i0) + 4 * g - 2 + pj.dx)
                      : (volatile void *)(IMG_LINE(pj.j0 + i0) + 4 * g + pj.dx);
        ar.n = (u32)n;
        ar.pan = (u32)pj.pan;
        plz_col_asm(&ar);
#ifdef PLZ_SELFTEST
        {
            volatile u8 *q = (volatile u8 *)ar.d;
            u32 bad = 0;
            for (int i = 0; i < n; i++, q += IMG_W) {
                u32 a = (u32)(a1[a16[i]] + a2[4 * i + a4[i]]);
                u32 b = (u32)(b1[b16[i]] + b2[4 * i + b4[i]]);
                if (q[0] != (u8)a || q[1] != (u8)b || q[2] != (u8)a || q[3] != (u8)b)
                    bad = 1;
            }
            ST_PAIRS = ST_PAIRS + 1;
            if (bad)
                ST_BAD = ST_BAD + 1;
        }
#endif
        return;
    }
#endif
    if (!pj.pan) {
        if (g >= 80)
            return;
        volatile u32 *d = (volatile u32 *)(IMG_LINE(pj.j0 + i0) + 4 * g + pj.dx);
        while (n--) {
            u32 a = (u32)(a1[*a16] + a2[*a4]);
            u32 b = (u32)(b1[*b16] + b2[*b4]);
            *d = ((a << 8 | b) & 0xFFFF) * 0x10001;
            a16++; a4++; a2 += 4;
            b16++; b4++; b2 += 4;
            d += IMG_W / 4;
        }
    } else {
        /* X = 4g - 2 .. 4g + 1: [A, B] at 4g - 2 (g >= 1), at 4g (g <= 79) */
        volatile u16 *d = (volatile u16 *)(IMG_LINE(pj.j0 + i0) + 4 * g - 2 + pj.dx);
        int lo = g >= 1, hi = g <= 79;
        while (n--) {
            u32 a = (u32)(a1[*a16] + a2[*a4]);
            u32 b = (u32)(b1[*b16] + b2[*b4]);
            u16 v = (u16)(a << 8 | b);
            if (lo)
                d[0] = v;
            if (hi)
                d[1] = v;
            a16++; a4++; a2 += 4;
            b16++; b4++; b2 += 4;
            d += IMG_W / 2;
        }
    }
}

/* a unit: columns 4u..4u + 3 in bands of PLZ_BAND rows, the band's rows
 * of each column in turn: neighbouring columns read nearly the same table
 * entries (lsini16 4 entries apart, lsini4 16, psini 8 / 4 bytes), so the
 * columns after the first find them in the cache (same pixels, another
 * order) */
#define PLZ_UNIT_COLS 4
#define PLZ_UNITS     ((PLZ_COLS + PLZ_UNIT_COLS - 1) / PLZ_UNIT_COLS)
#define PLZ_BAND      64
static RAMCODE void plz_unit(u32 u)
{
    u32 g0 = u * PLZ_UNIT_COLS, g1 = g0 + PLZ_UNIT_COLS;
    if (g1 > PLZ_COLS)
        g1 = PLZ_COLS;
    for (int i0 = 0; i0 < pj.n; i0 += PLZ_BAND) {
        int i1 = i0 + PLZ_BAND < pj.n ? i0 + PLZ_BAND : pj.n;
        for (u32 g = g0; g < g1; g++)
            plz_col(g, i0, i1);
    }
}

/* the line table of the back buffer: lines j0..j0 + n - 1 the image's, the
 * rest the black line (PART_PROF: image lines 2..55 the overlay's) */
static void plz_lines(int j0, int n)
{
    volatile u16 *lt = MARS_FRAMEBUFFER;
    for (int i = 0; i < 256; i++) {
        int y = i - IMG_TOP;
        int in = y >= j0 && y < j0 + n;
#ifdef PART_PROF
        in |= y >= 2 && y < 56;
#endif
        lt[i] = (u16)((in ? IMG_BYTE + (u32)y * IMG_W : BLACK_BYTE) >> 1);
    }
}

/* the frame for the copper state now: LC, the pan shown, k, l */
static void plz_draw(void)
{
    int j0 = (lc + 2) / 2;                  /* first j with 2j - lc - 1 >= 0 */
    int j1 = (lc + MAXY) / 2 + 1;           /* 2j - lc - 1 <= 279 */
    if (j1 > IMG_H)
        j1 = IMG_H;
    int n = j1 > j0 ? j1 - j0 : 0;
    if (n) {
        int r0 = 2 * j0 - lc - 1;
        /* even planes: k on odd rows, l on even rows (PLZ.C:108-129) */
        const s16 *pa = (r0 & 1) ? k : l, *pb = (r0 & 1) ? l : k;
        for (int i = 0; i < 4; i++) {
            pj.a[i] = pa[i];
            pj.b[i] = pb[i];
        }
        pj.j0 = j0;
        pj.n = n;
        pj.r0 = r0;
        pj.pan = scrl_shown ? 2 : 0;
#ifdef PLZ_DIAG
        pj.dx = DG_DX();
#endif
        split_post(JOB_PLZ, 0, 0, PLZ_UNITS);
        pal_ops();
        u32 w = SPLIT(0, 0, PLZ_UNITS, { plz_unit(u); DG_UNIT(); }, );
        SPLIT_REST(w, PLZ_UNITS, { plz_unit(u); DG_UNIT(); });
    }
    pal_ops();
    plz_lines(j0, n);
#ifdef PART_PROF
    pj.j0 = j0;
    pj.n = n;
#endif
    want_flip = 1;
}

/* ---- cube (VECT.C, PLZFILL.C, PLZA.ASM, SPLINE.ASM) ---- */

static const s16 cube_pt[8][3] = {      /* VECT.C:72-84 */
    {125, 125, 125}, {125, -125, 125}, {-125, -125, 125}, {-125, 125, 125},
    {125, 125, -125}, {125, -125, -125}, {-125, -125, -125}, {-125, 125, -125}
};
static const u8 cube_pg[6][5] = {       /* :86-92 p1..p4, color */
    {1, 2, 3, 0, 0}, {7, 6, 5, 4, 0}, {0, 4, 5, 1, 1},
    {1, 5, 6, 2, 2}, {2, 6, 7, 3, 1}, {3, 7, 4, 0, 2}
};
static s16 pxx[8], pyy[8], pzz[8], pxxx[8], pyyy[8];
static s16 ptodraw[6];
static int polys;
static s16 light_src[6], lls[6];
static s16 cxx, cxy, cxz, cyx, cyy, cyz, czx, czy, czz;
static s16 kx, ky, kz, dis, tx, ty, ls_kx, ls_ky, ls_x, ls_y, ls_z;
static int page, frames;
static u8 fpal[768], cpal[768];         /* VECT.C:36, PLZFILL.C:20 */

/* the frame buffers' rows: [left, right] in VGA pixels as do_block's ctau
 * (left 640, right 0: none), kept part, of the faces in each buffer */
static s16 old_rows[2][CUBE_ROWS][2];
static int bb;                          /* back buffer index */

/* the cube's line table: line j shows row 2j / 3 (TWEAK.ASM tw_opengraph:
 * each row 3 of the 400 lines), the page's pan (0 / 2 pixels) */
static void cube_lines(int pan)
{
    volatile u16 *lt = MARS_FRAMEBUFFER;
    for (int i = 0; i < 256; i++) {
        int y = i - IMG_TOP;
        u32 b = BLACK_BYTE;
        if (y >= 0 && y < IMG_H)
            b = CUBE_BYTE + (u32)(2 * y / 3) * CUBE_W + (u32)pan;
#ifdef PART_PROF
        if (y >= 2 && y < 56)
            b = IMG_BYTE + (u32)y * IMG_W;
#endif
        lt[i] = (u16)(b >> 1);
    }
}

static inline s16 w16(s32 v) { return (s16)v; }

/* SPLINE.ASM:21-73: 8 values from 4 rows of buu, each sum >> 15 (shld:
 * floor) to 16 bits */
static void getspl(int position)
{
    u16 di = (u16)position;
    const s16 *si = buu + (di >> 8) * 8;
    const s16 *c = spline + (di & 255);
    s16 v[8];
    for (int i = 0; i < 8; i++) {
        u32 s = (u32)((s32)si[3 * 8 + i] * c[0]) + (u32)((s32)si[2 * 8 + i] * c[256])
              + (u32)((s32)si[1 * 8 + i] * c[512]) + (u32)((s32)si[i] * c[768]);
        v[i] = (s16)((s32)s >> 15);
    }
    tx = v[0]; ty = v[1]; dis = v[2]; kx = v[3];
    ky = v[4]; kz = v[5]; ls_kx = v[6]; ls_ky = v[7];
}

static void count_const(void)           /* VECT.C:153-178 */
{
    s32 SX = sinit[kx], SY = sinit[ky], SZ = sinit[kz];
    s32 CX = sinit[kx + 256], CY = sinit[ky + 256], CZ = sinit[kz + 256];
    cxx = w16((CY * CZ) >> 22);
    cxy = w16((CY * SZ) >> 22);
    cxz = w16((-SY) >> 7);
    cyx = w16((s32)((u32)(((SX * CZ + 16384) >> 15) * SY) - (u32)(CX * SZ)) >> 22);
    cyy = w16((s32)((u32)(((SX * SY + 16384) >> 15) * SZ) + (u32)(CX * CZ)) >> 22);
    cyz = w16((CY * SX) >> 22);
    czx = w16((s32)((u32)(((CX * CZ + 16384) >> 15) * SY) + (u32)(SX * SZ)) >> 22);
    czy = w16((s32)((u32)(((CX * SY + 16384) >> 15) * SZ) - (u32)(SX * CZ)) >> 22);
    czz = w16((CY * CX) >> 22);
}

/* one coordinate of VECT.C:188-190 in 16-bit ints: ((x * a >> 1) + (y * b
 * >> 1) + (z * c >> 1) >> 7) + add */
static s16 rot1(s16 x, s16 y, s16 z, s16 a, s16 b, s16 c, s16 add)
{
    s16 v = w16(w16(w16(x * a) >> 1) + w16(w16(y * b) >> 1));
    v = w16(v + w16(w16(z * c) >> 1));
    return w16((v >> 7) + add);
}

static void rotate(void)                /* VECT.C:180-201 */
{
    for (int a = 0; a < 8; a++) {
        s16 x = cube_pt[a][0], y = cube_pt[a][1], z = cube_pt[a][2];
        s16 xx = rot1(x, y, z, cxx, cxy, cxz, tx);
        s16 yy = rot1(x, y, z, cyx, cyy, cyz, ty);
        s16 zz = rot1(x, y, z, czx, czy, czz, dis);
        pxx[a] = xx; pyy[a] = yy; pzz[a] = zz;
        pxxx[a] = w16(hw_div((s32)xx * 256, zz) + 160 + 160);
        pyyy[a] = w16(hw_div((s32)yy * 142, zz) + 66);
    }
}

static void shadepal(u8 *f, const u8 *p, int shd)   /* PLZA.ASM:264-286 */
{
    u32 dl = (u32)shd & 255;
    for (int i = 0; i < 192; i++)
        f[i] = (u8)((p[i] * dl) >> 6);
}

static void sort_faces(void)            /* VECT.C:203-246 (32-bit longs) */
{
    int p = 0;
    for (int a = 0; a < 6; a++) {
        const u8 *g = cube_pg[a];
        s32 x = pxx[g[0]], y = pyy[g[0]], z = pzz[g[0]];
        s32 ax = w16(pxx[g[1]] - x), ay = w16(pyy[g[1]] - y), az = w16(pzz[g[1]] - z);
        s32 bx = w16(pxx[g[2]] - x), by = w16(pyy[g[2]] - y), bz = w16(pzz[g[2]] - z);
        u32 nx = (u32)(ay * bz) - (u32)(az * by);
        u32 ny = (u32)(az * bx) - (u32)(ax * bz);
        u32 nz = (u32)(ax * by) - (u32)(ay * bx);
        s32 s = (s32)((u32)-x * nx + (u32)-y * ny + (u32)-z * nz);
        if (s > 0)
            continue;
        s = (s32)((u32)ls_x * nx + (u32)ls_y * ny + (u32)ls_z * nz) / 250000 + 32;
        light_src[p] = (s16)s;
        int c = g[4];
        if (lls[p] != light_src[p]) {
            shadepal(&fpal[c * 64 * 3], &cpal[c * 64 * 3], light_src[p]);
            lls[p] = light_src[p];
        }
        ptodraw[p++] = (s16)a;
    }
    polys = p;
}

static void calculate(void)             /* VECT.C:132-151 */
{
    getspl(4 * 256 + frames * 4);
    kx &= 1023; ky &= 1023; kz &= 1023;
    ls_kx &= 1023; ls_ky &= 1023;
    ls_y = w16(sinit[ls_kx + 256] >> 8);
    ls_x = w16(w16((sinit[ls_kx] >> 8) * (sinit[ls_ky] >> 8)) >> 7);
    ls_z = w16(w16((sinit[ls_kx] >> 8) * (sinit[ls_ky + 256] >> 8)) >> 7);
    count_const();
    rotate();
    sort_faces();
}

/* do_poly's blocks (PLZFILL.C:124-175): do_block(m - yy) with the edge
 * state at its start (PLZA.ASM:29-50). Row y of a block has the state of
 * y - y0 steps (PLZA.ASM:194-210 adds them each row; 32-bit wrap-around,
 * so the start + (y - y0) x the step is the same value). Rows < 0 are
 * stepped over, rows >= 134 end the block (:74-77). */
typedef struct {
    s16 y0, y1;
    s32 xx1, xx2, ax1, ax2;
    s32 txx1, txy1, txx2, txy2, tax1, tay1, tax2, tay2;
} cblock;
#define MAX_BLOCKS 24
/* the frame's job, read by the slave too (written before split_post) */
static struct {
    cblock b[MAX_BLOCKS];
    u8 first[6], nb[6], color[6], dd[6];
    int polys, buf;
    u32 dx;                     /* PLZ_DIAG: 0 (the cube draws to the frame buffer) */
    u32 cm;                     /* PLZ_DIAG: the cells' way (DG_CM), else 0 */
} cj;
static int nblocks;
static cblock eb;                       /* the edges now */

/* PLZA.ASM:13-20. In SDRAM, as a row reads them (ROM reads are slow):
 * the section is needed, as GCC puts tables that are never written into
 * .rodata (ROM) even when they are not const (tools/rom-refs.sh) */
static u8 start_mask[4] RAMDATA = { 15, 14, 12, 8 };
static u8 end_mask[4] RAMDATA = { 1, 3, 7, 15 };

/* a row's divisions: the SH-2's division unit (hw.h hw_div, same result
 * as C's /), not libgcc's __sdivsi3, which is in ROM (hardware 2026-12-06:
 * the rows' setup was 32% of the cube's master time) */
#if defined(__sh__) || defined(__SH2__)
#define ROW_DIV(n, d) hw_div((n), (d))
#else
#define ROW_DIV(n, d) ((n) / (d))
#endif

/* cell (byte) b of a row: pixels 4b..4b + 3; kept cells: VGA x 160..483 */
#define CELL_IN(b)  ((u32)(b) - CUBE_X0 / 4 <= (CUBE_W - 4) / 4)

/* an end cell: the texel (never 0: kuva 1..63 + 0 / 64 / 128) as byte
 * writes into the pixels of mask m */
static RAMCODE void cell_mask(volatile u8 *row, u32 b, u32 m, u32 v)
{
    if (!CELL_IN(b))
        return;
    volatile u8 *p = row + 4 * b - CUBE_X0;
    if (m & 1) p[0] = (u8)v;
    if (m & 2) p[1] = (u8)v;
    if (m & 4) p[2] = (u8)v;
    if (m & 8) p[3] = (u8)v;
}

/* [ds:bx + (u8)[fs:bx]] (PLZA.ASM:153-155): kuva of the color, dist1 row
 * bh + dd (fs = dist1 + dd * 256; distd = the dist rows from dd) */
#define TEXEL(bx) ((u32)kuva[((bx) + (u8)distd[(bx) >> 8 & 255]) & 0xFFFF] + color)

/* one texture step of the inner loop (PLZA.ASM:153-157): movzx si,
 * [fs:bx]; add ecx, eax; mov ah / al, [ds:bx + si]; adc ebx, edx; adc bh,
 * 0. eax's low half is ah:al (lo), the high half addx's fraction (hi).
 * bh is the texture row and stays below 255, so adc bh, 0 is a plain add
 * of 256 (the host harness compares all 1701 cube frames with the byte-
 * exact asm model: 0 pixels differ, 2026-12-06). Then the cell: the texel
 * in all 4 pixels. */
#define TSTEP(SLOT, WRITE) do {                                         \
        u32 t_ = (u32)kuva[(u16)ebx + (u8)distd[(u8)(ebx >> 8)]] + color; \
        u32 n_ = ecx + (hi | lo);                                       \
        u32 c_ = n_ < ecx;                                              \
        ecx = n_;                                                       \
        SLOT;                                                           \
        u32 s_ = ebx + edx;                                             \
        u32 c2_ = s_ < ebx;                                             \
        u32 s2_ = s_ + c_;                                              \
        c2_ |= s2_ < s_;                                                \
        ebx = s2_ + (c2_ << 8);                                         \
        if (WRITE) {                                                    \
            u32 v_ = t_ | t_ << 8;                                      \
            *d = v_ | v_ << 16;                                         \
        }                                                               \
        d--;                                                            \
    } while (0)
#define SLOT_AL (lo = (lo & 0xFF00) | t_)
#define SLOT_AH (lo = (lo & 0x00FF) | t_ << 8)

#if defined(__sh__) || defined(__SH2__)
/* SH-2 code of TSTEP (the C above compiles to ~38 instructions a step).
 * a = hi | lo (eax). addc does the add / adc pair of PLZA.ASM:155-157
 * with T as the carry. A load's value is used two instructions later at
 * the earliest (SH-2 load-use stall). swap.b puts bh in the low byte
 * (bh = the dist row). The texel needs no extu.b: kuva1 is 1..63
 * (measured over its 16384 bytes, host harness 2026-12-06), so the
 * sign-extending mov.b gives it as it is. */
#define TS_TEX   "mov.b  @(r0,%9),%5\n\t"
#define TS_STORE "mov.l  %6,@-%3\n\t"
#define TS_HEAD(TEX)                                                    \
        "swap.b %0,r0\n\t"                                              \
        "extu.b r0,r0\n\t"                                              \
        "mov.b  @(r0,%10),r0\n\t"       /* dist[bh] */                  \
        "extu.w %0,%5\n\t"                                              \
        "extu.b r0,r0\n\t"                                              \
        "add    %5,r0\n\t"                                              \
        TEX                             /* kuva[bx + (u8)dist] */       \
        "clrt\n\t"                                                      \
        "addc   %2,%1\n\t"              /* add ecx, eax */              \
        "addc   %8,%0\n\t"              /* adc ebx, edx */              \
        "movt   %6\n\t"                                                 \
        "shll8  %6\n\t"                                                 \
        "add    %6,%0\n\t"              /* adc bh, 0 */                 \
        "add    %11,%5\n\t"             /* the texel + color */
/* mov ah, texel (%6 = texel << 8 after it) */
#define TS_AH                                                           \
        "swap.b %5,%6\n\t"                                              \
        "extu.b %2,%2\n\t"                                              \
        "or     %6,%2\n\t"                                              \
        "or     %7,%2\n\t"
/* mov al, texel */
#define TS_AL                                                           \
        "shlr8  %2\n\t"                                                 \
        "shll8  %2\n\t"                                                 \
        "or     %5,%2\n\t"

/* np pairs of TSTEP(SLOT_AH, 1); TSTEP(SLOT_AL, 1): the cells are stored
 * with pre-decrement, so p is d + 1 */
#define TS_PAIRS_FN(NAME, TEX, STORE)                                   \
static inline __attribute__((always_inline)) void                       \
NAME(u32 *ebx, u32 *ecx, u32 *a, volatile u32 **p, u32 np, u32 hi,      \
     u32 edx, const u8 *kuva, const s8 *distd, u32 color)               \
{                                                                       \
    u32 b = *ebx, c = *ecx, x = *a, n = np, t, w;                       \
    volatile u32 *q = *p;                                               \
    __asm__ volatile(                                                   \
        "1:\n\t"                                                        \
        TS_HEAD(TEX)                                                    \
        TS_AH                                                           \
        "or     %5,%6\n\t"              /* the texel in all 4 pixels */ \
        "swap.w %6,r0\n\t"                                              \
        "or     r0,%6\n\t"                                              \
        STORE                                                           \
        TS_HEAD(TEX)                                                    \
        TS_AL                                                           \
        "swap.b %5,%6\n\t"                                              \
        "or     %5,%6\n\t"                                              \
        "swap.w %6,r0\n\t"                                              \
        "or     r0,%6\n\t"                                              \
        "dt     %4\n\t"                                                 \
        "bf.s   1b\n\t"                                                 \
        STORE                                                           \
        : "+r"(b), "+r"(c), "+r"(x), "+r"(q), "+r"(n), "=&r"(t), "=&r"(w) \
        : "r"(hi), "r"(edx), "r"(kuva), "r"(distd), "r"(color)          \
        : "r0", "t", "memory");                                         \
    *ebx = b;                                                           \
    *ecx = c;                                                           \
    *a = x;                                                             \
    *p = q;                                                             \
}
TS_PAIRS_FN(tstep_pairs, TS_TEX, TS_STORE)
#ifdef PLZ_DIAG
#endif

/* np pairs of TSTEP(SLOT_AH, 0); TSTEP(SLOT_AL, 0): the steps of the
 * cells right of the kept ones, which only move the texture state */
static inline __attribute__((always_inline)) void
tskip_pairs(u32 *ebx, u32 *ecx, u32 *a, u32 np, u32 hi,
            u32 edx, const u8 *kuva, const s8 *distd, u32 color)
{
    u32 b = *ebx, c = *ecx, x = *a, n = np, t, w, q = 0;
    __asm__ volatile(
        "1:\n\t"
        TS_HEAD(TS_TEX)
        TS_AH
        TS_HEAD(TS_TEX)
        "dt     %4\n\t"
        TS_AL
        "bf     1b\n\t"
        : "+r"(b), "+r"(c), "+r"(x), "+r"(q), "+r"(n), "=&r"(t), "=&r"(w)
        : "r"(hi), "r"(edx), "r"(kuva), "r"(distd), "r"(color)
        : "r0", "t");
    *ebx = b;
    *ecx = c;
    *a = x;
}
#endif


/* PLZA.ASM:79-191: one row of a face with the edge state e into the frame
 * buffer row; [l, r] the row's ctau */
static RAMCODE void block_row(volatile u8 *row, const cblock *e, u32 color,
                              const s8 *distd, u16 *l, u16 *r)
{
    u16 ax = (u16)((u32)e->xx2 >> 16), si = (u16)((u32)e->xx1 >> 16);
    if (ax <= *l)
        *l = ax;
    if (si >= *r)
        *r = si;
    u32 lb = ax >> 2, rb = si >> 2;
    if (rb < lb)
        return;
    u32 n = rb - lb;
    u32 bxl = ((u32)e->txy2 >> 8 & 0xFF00) | ((u32)e->txx2 >> 16 & 0xFF);
    if (n == 0) {                       /* @@singlebyte */
        cell_mask(row, lb, start_mask[ax & 3] & end_mask[si & 3], TEXEL(bxl));
        return;
    }
    if (n >= 2) {
        /* cells rb - 1 .. lb + 1, right to left: step i is cell rb - 1 - i
         * and goes to ah when i and cnt have the same parity (the odd
         * byte, then plz_y's pairs) */
        s32 cnt = (s32)n - 1;
        s32 addy = ROW_DIV(e->txy2 - e->txy1, cnt);
        s32 addx = ROW_DIV(e->txx2 - e->txx1, cnt);
        u32 ecx = (u32)addy;
        u32 hi = (u32)addx << 16, lo = (u32)addx >> 16 & 0xFFFF;
        u32 edx = (u32)addy << 16 | ((u32)addy >> 16 & 0xFF) << 8
                | ((u32)addx >> 16 & 0xFF);
        if (edx & 0x80)                 /* dec dh */
            edx = (edx & 0xFFFF00FFu) | ((edx - 0x100) & 0xFF00);
        u32 ebx = (u32)e->txy1 << 16 | ((u32)e->txy1 >> 16 & 0xFF) << 8
                | ((u32)e->txx1 >> 16 & 0xFF);
        volatile u32 *d = (volatile u32 *)(row + 4 * rb - CUBE_X0) - 1;
        /* the kept cells 40..120: steps before i0 write nothing, steps
         * from i1 on are not needed (their cells are off the left) */
        s32 i0 = (s32)rb - 1 - (CUBE_X0 + CUBE_W) / 4 + 1;
        s32 i1 = (s32)rb - 1 - CUBE_X0 / 4 + 1;
        if (i0 < 0) i0 = 0;
        if (i1 > cnt) i1 = cnt;
        s32 i = 0;
        s32 ie = i0 < i1 ? i0 : i1;     /* the steps that write nothing */
#ifdef PLZ_DIAG
        if (cj.cm == 1 || cj.cm == 2)   /* the row's setup only */
            return;
#endif
#if defined(__sh__) || defined(__SH2__)
        if (i < ie && (i & 1) != (cnt & 1)) {
            TSTEP(SLOT_AL, 0);
            i++;
        }
        if (i + 1 < ie) {
            u32 np = (u32)(ie - i) >> 1, a = hi | lo;
#ifdef PLZ_SELFTEST
            u32 rb_ = ebx, rc_ = ecx, rl_ = lo;
            {
                u32 ebx = rb_, ecx = rc_, lo = rl_, w_;
                volatile u32 *d = &w_;
                for (u32 k = 0; k < np; k++) {
                    TSTEP(SLOT_AH, 0);
                    TSTEP(SLOT_AL, 0);
                }
                (void)d;
                rb_ = ebx; rc_ = ecx; rl_ = lo;
            }
#endif
            tskip_pairs(&ebx, &ecx, &a, np, hi, edx, kuva, distd, color);
            lo = a & 0xFFFF;
            d -= 2 * np;
            i += 2 * (s32)np;
#ifdef PLZ_SELFTEST
            ST_PAIRS = ST_PAIRS + 1;
            if (ebx != rb_ || ecx != rc_ || lo != rl_ || a >> 16 != hi >> 16)
                ST_BAD = ST_BAD + 1;
#endif
        }
#endif
        for (; i < ie; i++) {
            if ((i & 1) == (cnt & 1))
                TSTEP(SLOT_AH, 0);
            else
                TSTEP(SLOT_AL, 0);
        }
        if (i < i1 && (i & 1) != (cnt & 1)) {
            TSTEP(SLOT_AL, 1);
            i++;
        }
#if defined(__sh__) || defined(__SH2__)
        if (i + 1 < i1) {
            u32 np = (u32)(i1 - i) >> 1, a = hi | lo;
            volatile u32 *p = d + 1;
#ifdef PLZ_SELFTEST
            u32 rb_ = ebx, rc_ = ecx, rl_ = lo, rv[64];
            volatile u32 *rd_ = d;
            {
                u32 ebx_ = ebx, ecx_ = ecx, lo_ = lo;
                u32 v_[64];
                u32 *dd_ = v_;
                for (u32 k = 0; k < np && k < 32; k++) {
                    for (int h = 0; h < 2; h++) {
                        u32 ebx = ebx_, ecx = ecx_, lo = lo_;
                        u32 w_ = 0;
                        volatile u32 *d = &w_;
                        if (h == 0) TSTEP(SLOT_AH, 1); else TSTEP(SLOT_AL, 1);
                        (void)d;
                        ebx_ = ebx; ecx_ = ecx; lo_ = lo;
                        *dd_++ = w_;
                    }
                }
                rb_ = ebx_; rc_ = ecx_; rl_ = lo_;
                for (u32 k = 0; k < 2 * np && k < 64; k++)
                    rv[k] = v_[k];
            }
#endif
#ifdef PLZ_DIAG
#endif
            tstep_pairs(&ebx, &ecx, &a, &p, np, hi, edx, kuva, distd, color);
            lo = a & 0xFFFF;
            d = p - 1;
            i += 2 * (s32)np;
#ifdef PLZ_SELFTEST
            if (np <= 32) {
                u32 bad = ebx != rb_ || ecx != rc_ || lo != rl_ || a >> 16 != hi >> 16;
                for (u32 k = 0; k < 2 * np; k++)
                    if (rd_[-(s32)k] != rv[k])
                        bad = 1;
                ST_PAIRS = ST_PAIRS + 1;
                if (bad)
                    ST_BAD = ST_BAD + 1;
            }
#endif
        }
#else
        for (; i + 1 < i1; i += 2) {
            TSTEP(SLOT_AH, 1);
            TSTEP(SLOT_AL, 1);
        }
#endif
        if (i < i1)
            TSTEP(SLOT_AH, 1);
    }
    {                                   /* @@twobyte: the end cells */
        u32 bxr = ((u32)e->txy1 >> 8 & 0xFF00) | ((u32)e->txx1 >> 16 & 0xFF);
        u32 ch = TEXEL(bxr);
        cell_mask(row, lb, start_mask[ax & 3], TEXEL(bxl));
        cell_mask(row, rb, end_mask[si & 3], ch);
    }
}

/* the pixels of a cell kept by the clearing, as a 32-bit mask in memory
 * order (bytes 0xFF / 0): from pixel k on, up to pixel k */
static union { u8 b[4]; u32 w; } keep_from[4], keep_to[4];

/* rows 4u..4u + 3: the faces into the back buffer, then the cells of the
 * buffer's old rows outside the new [left, right] back to 0: whole cells
 * as 32-bit words, the pixels beside left and right by reading the cell
 * (byte writes of 0 are lost); see the top */
#define CUBE_UNIT_ROWS 4
#define CUBE_UNITS ((CUBE_ROWS + CUBE_UNIT_ROWS - 1) / CUBE_UNIT_ROWS)
static RAMCODE void cube_unit(u32 u)
{
#ifdef PLZ_DIAG
    if (cj.cm == 3)                     /* nothing: the job's own cost */
        return;
#endif
    for (int r = (int)u * CUBE_UNIT_ROWS; r < ((int)u + 1) * CUBE_UNIT_ROWS && r < CUBE_ROWS; r++) {
        volatile u8 *row = CUBE_ROW(r) + cj.dx;
        u16 l = 640, rr = 0;            /* clrtau (PLZFILL.C:67) */
        for (int p = 0; p < cj.polys; p++) {
            const cblock *b = &cj.b[cj.first[p]];
            int k = cj.nb[p];
            while (k && r >= b->y1) {
                b++;
                k--;
            }
            if (!k || r < b->y0)
                continue;
            u32 d = (u32)(r - b->y0);
            cblock e;
            e.xx1 = (s32)((u32)b->xx1 + d * (u32)b->ax1);
            e.xx2 = (s32)((u32)b->xx2 + d * (u32)b->ax2);
            e.txx1 = (s32)((u32)b->txx1 + d * (u32)b->tax1);
            e.txy1 = (s32)((u32)b->txy1 + d * (u32)b->tay1);
            e.txx2 = (s32)((u32)b->txx2 + d * (u32)b->tax2);
            e.txy2 = (s32)((u32)b->txy2 + d * (u32)b->tay2);
            block_row(row, &e, cj.color[p], distrow + cj.dd[p], &l, &rr);
        }
#ifdef PLZ_DIAG
        if (cj.cm == 2)                 /* no clearing */
            continue;
#endif
        s16 *old = old_rows[cj.buf][r];
        int l0 = l, r0 = rr;
        if (l0 < CUBE_X0) l0 = CUBE_X0;
        if (r0 > CUBE_X0 + CUBE_W - 1) r0 = CUBE_X0 + CUBE_W - 1;
        if (old[0] <= old[1]) {
            int oc0 = (old[0] - CUBE_X0) >> 2, oc1 = (old[1] - CUBE_X0) >> 2;
            volatile u32 *c = (volatile u32 *)row;
            if (l0 > r0) {                  /* no new pixels */
                for (int i = oc0; i <= oc1; i++)
                    c[i] = 0;
            } else {
                int nc0 = (l0 - CUBE_X0) >> 2, nc1 = (r0 - CUBE_X0) >> 2;
                for (int i = oc0; i < nc0 && i <= oc1; i++)
                    c[i] = 0;
                for (int i = nc1 + 1 > oc0 ? nc1 + 1 : oc0; i <= oc1; i++)
                    c[i] = 0;
                if ((l0 & 3) && old[0] < l0)
                    c[nc0] &= keep_from[l0 & 3].w;
                if ((r0 & 3) != 3 && old[1] > r0)
                    c[nc1] &= keep_to[r0 & 3].w;
            }
        }
        old[0] = (s16)l0;
        old[1] = (s16)r0;
    }
}

static const s16 txt[4][2] = { {64, 4}, {190, 4}, {190, 60}, {64, 60} };

static void edge1(const s16 (*pn)[2], int s, int d)   /* PLZFILL.C:101-108 */
{
    s32 dx = pn[d][0] - pn[s][0], dy = pn[d][1] - pn[s][1];
    if (dy == 0)
        dy++;
    eb.ax1 = hw_div(65536 * dx, dy);
    eb.xx1 = (s32)((u32)(s32)pn[s][0] << 16) + 0x8000;
    eb.txx1 = ((s32)txt[s][0] << 16) + 0x8000;
    eb.txy1 = ((s32)txt[s][1] << 16) + 0x8000;
    eb.tax1 = hw_div(65536 * (txt[d][0] - txt[s][0]), dy);
    eb.tay1 = hw_div(65536 * (txt[d][1] - txt[s][1]), dy);
}

static void edge2(const s16 (*pn)[2], int s, int d)   /* :110-117 */
{
    s32 dx = pn[d][0] - pn[s][0], dy = pn[d][1] - pn[s][1];
    if (dy == 0)
        dy++;
    eb.ax2 = hw_div(65536 * dx, dy);
    eb.xx2 = (s32)((u32)(s32)pn[s][0] << 16) + 0x8000;
    eb.txx2 = ((s32)txt[s][0] << 16) + 0x8000;
    eb.txy2 = ((s32)txt[s][1] << 16) + 0x8000;
    eb.tax2 = hw_div(65536 * (txt[d][0] - txt[s][0]), dy);
    eb.tay2 = hw_div(65536 * (txt[d][1] - txt[s][1]), dy);
}

/* do_poly (PLZFILL.C:82-176): its do_block calls as blocks of face p */
static void do_poly(int p, const s16 (*pn)[2], int color, int dd)
{
    static const u8 kuvatau[4] = { 0, 64, 128, 0 };   /* kuva1, 2, 3, 1 */
    int n = 0, yy;
    dd = (dd + 1) & 63;
    for (int a = 1; a < 4; a++)
        if (pn[a][1] < pn[n][1])
            n = a;
    int s1 = n, s2 = n, d1 = (s1 + 1) & 3, d2 = (s2 - 1) & 3;
    edge1(pn, s1, d1);
    edge2(pn, s2, d2);
    yy = pn[s1][1];
    cj.first[p] = (u8)nblocks;
    cj.color[p] = kuvatau[color & 3];
    cj.dd[p] = (u8)dd;
    for (n = 0; n < 4;) {
        int m = pn[d1][1] < pn[d2][1] ? pn[d1][1] : pn[d2][1];
        if (m > yy) {                   /* do_block(m - yy) */
            if (nblocks < MAX_BLOCKS) {
                eb.y0 = (s16)yy;
                eb.y1 = (s16)m;
                cj.b[nblocks++] = eb;
            }
            /* the edges after its rows (PLZA.ASM:194-210; after a block
             * that ended at row 134 nothing more is drawn) */
            u32 d = (u32)(m - yy);
            eb.xx1 = (s32)((u32)eb.xx1 + d * (u32)eb.ax1);
            eb.xx2 = (s32)((u32)eb.xx2 + d * (u32)eb.ax2);
            eb.txx1 = (s32)((u32)eb.txx1 + d * (u32)eb.tax1);
            eb.txy1 = (s32)((u32)eb.txy1 + d * (u32)eb.tay1);
            eb.txx2 = (s32)((u32)eb.txx2 + d * (u32)eb.tax2);
            eb.txy2 = (s32)((u32)eb.txy2 + d * (u32)eb.tay2);
        }
        yy = m;
        if (pn[d1][1] == pn[d2][1]) {
            s1 = d1; d1 = (s1 + 1) & 3;
            s2 = d2; d2 = (s2 - 1) & 3;
            n += 2;
            edge1(pn, s1, d1);
            edge2(pn, s2, d2);
        } else if (pn[d1][1] < pn[d2][1]) {
            s1 = d1; d1 = (s1 + 1) & 3; n++;
            edge1(pn, s1, d1);
        } else {
            s2 = d2; d2 = (s2 - 1) & 3; n++;
            edge2(pn, s2, d2);
        }
    }
    cj.nb[p] = (u8)(nblocks - cj.first[p]);
}

/* draw (VECT.C:249-263) and clear: the faces' blocks, then the rows shared
 * by the two SH2s; the line table with the page's pan */
static void draw_frame(int pan)
{
    nblocks = 0;
    for (int a = 0; a < polys; a++) {
        const u8 *g = cube_pg[ptodraw[a]];
        s16 pn[4][2];
        for (int i = 0; i < 4; i++) {
            pn[i][0] = w16(pxxx[g[i]] + (page & 1) * 2);
            pn[i][1] = pyyy[g[i]];
        }
        do_poly(a, pn, g[4], frames & 63);
    }
    cj.polys = polys;
    cj.buf = bb;
#ifdef PLZ_DIAG
    cj.dx = 0;
    cj.cm = DG_CM();
#endif
    DG_FRT(dg_ta);
    split_post(JOB_PLZ, 1, 0, CUBE_UNITS);
    u32 w = SPLIT(0, 0, CUBE_UNITS, { cube_unit(u); DG_UNIT(); }, );
    DG_FRT(dg_tb);
    SPLIT_REST(w, CUBE_UNITS, { cube_unit(u); DG_UNIT(); });
    DG_FRT(dg_tc);
    cube_lines(pan);
    want_flip = 1;
}

/* the slave's share: a = 0 the plasma's columns, 1 the cube's rows */
RAMCODE void plz_slave(u32 kind, u32 a, const void *b, u32 seq)
{
    (void)kind; (void)b;
    u32 tag = SPLIT_SLAVE_TAG(seq);
    cache_purge();              /* the job's data as the master wrote it */
    if (a)
        SPLIT(1, tag, CUBE_UNITS, cube_unit(u), );
    else
        SPLIT(1, tag, PLZ_UNITS, plz_unit(u), );
}

static void initvect(void)              /* PLZFILL.C:25-68 (sini, kuva: ROM) */
{
    for (int i = 0; i < 768; i++)
        cpal[i] = fpal[i] = 0;
    for (int a = 1; a < 32; a++) {
        cpal[0 * 192 + a * 3] = 0; cpal[0 * 192 + a * 3 + 1] = 0;
        cpal[0 * 192 + a * 3 + 2] = (u8)(a * 2);
    }
    for (int a = 0; a < 32; a++) {
        cpal[0 * 192 + a * 3 + 32 * 3] = (u8)(a * 2);
        cpal[0 * 192 + a * 3 + 1 + 32 * 3] = (u8)(a * 2);
        cpal[0 * 192 + a * 3 + 2 + 32 * 3] = 63;
    }
    for (int a = 0; a < 32; a++) {
        cpal[1 * 192 + a * 3] = (u8)(a * 2); cpal[1 * 192 + a * 3 + 1] = 0;
        cpal[1 * 192 + a * 3 + 2] = 0;
    }
    for (int a = 0; a < 32; a++) {
        cpal[1 * 192 + a * 3 + 32 * 3] = 63;
        cpal[1 * 192 + a * 3 + 1 + 32 * 3] = (u8)(a * 2);
        cpal[1 * 192 + a * 3 + 2 + 32 * 3] = 0;
    }
    for (int a = 0; a < 32; a++) {
        cpal[2 * 192 + a * 3] = (u8)a; cpal[2 * 192 + a * 3 + 1] = 0;
        cpal[2 * 192 + a * 3 + 2] = (u8)(a * 2 / 3);
    }
    for (int a = 0; a < 32; a++) {
        cpal[2 * 192 + a * 3 + 32 * 3] = (u8)(31 - a);
        cpal[2 * 192 + a * 3 + 1 + 32 * 3] = (u8)(a * 2);
        cpal[2 * 192 + a * 3 + 2 + 32 * 3] = 21;
    }
    for (int i = 0; i < 6; i++)
        light_src[i] = lls[i] = 0;
    page = 0;
    frames = 0;
}

/* ---- the part ---- */

void plz_init(void)
{
    wk = (u8 *)part_work;
    const u8 *pt = demo_data(DATA_PTAU, 0);
    for (int i = 0; i < 256; i++)
        ptau[i] = i < 129 ? pt[i] : 0;  /* char ptau[256] = 129 values */
    sinit = (const s16 *)demo_data(DATA_SINIT, 0);
    spline = (const s16 *)demo_data(DATA_SPLINE, 0);
    buu = (const s16 *)demo_data(DATA_BUU, 0);
    phase = P_WAIT;
    armed = 0;
    flip_pending = pal_pending = want_flip = 0;
    bb = 0;
#ifdef PART_PROF
    t_max = t_plz = t_cube = n_over = 0;
#endif
}

/* PLZ.C:80-87 after the wait: the tables to SDRAM (cached), init_plz,
 * both buffers 0 with the black line table, all colours 63 */
static void plz_start(void)
{
    u32 *w = (u32 *)wk;
    const u32 *s = (const u32 *)demo_data(DATA_PSINI, 0);
    for (int i = 0; i < 16384 / 4; i++) *w++ = *s++;
    psini = (const s8 *)wk;
    for (int t = 0; t < 2; t++) {       /* lsini4, lsini16 by parity */
        const s16 *l = (const s16 *)demo_data(t ? DATA_LSINI16 : DATA_LSINI4, 0);
        s16 *h = (s16 *)(wk + 16384 + 16384 * t);
        for (int p = 0; p < 2; p++)
            for (int j = 0; j < 4096; j++)
                h[p * 4096 + j] = l[2 * j + p];
        if (t) {
            lsini16p[0] = h;
            lsini16p[1] = h + 4096;
        } else {
            lsini4p[0] = h;
            lsini4p[1] = h + 4096;
        }
    }
    pals = (s16 (*)[768])(wk + 49152);
    init_plz();
    for (int i = 0; i < 2; i++) {
        video_fill(0);
        video_set_border(0);
        plz_lines(0, 0);
        video_flip();
    }
    for (int i = 0; i < 768; i++)
        demo_dac[i] = 63;
    dac_upload();
    for (int i = 0; i < 768 * 2; i++)   /* COPPER.ASM:184 (0 in the .exe) */
        fadepal[i] = 0;
    for (int i = 0; i < 4; i++) {
        il[i] = inittable[0][i];
        ik[i] = inittable[0][4 + i];
    }
    initpparas();                       /* C++ (see the top) */
    cop_plz = 1;
    lc = 60;                            /* PLZ.C:189 set_plzstart(60) */
    pompi = 0;
    cop_scrl = scrl_shown = 0;
    do_pal = 0;
    npq = 0;
    curpal = 0;
    ttptr = 0;
    cop_drop = 128;                     /* :84-85 */
    cop_fadepal = pals[curpal++];
    mframe0 = SHARED->s_tick_count;     /* :81 dis_setmframe(0) */
    bb = 0;
}

/* VECT.C:114 tw_opengraph: both buffers 0, the cube's line table */
static void vect_start(void)
{
    kuva = demo_data(DATA_KUVA, 0);
    {
        u32 *w = (u32 *)wk;
        const u32 *s = (const u32 *)kuva;
        for (int i = 0; i < (16384 + 128) / 4; i++)
            *w++ = *s++;
    }
    kuva = wk;
    distrow = (const s8 *)(wk + 16384);
    for (int k = 0; k < 4; k++)
        for (int i = 0; i < 4; i++) {
            keep_from[k].b[i] = i >= k ? 0xFF : 0;
            keep_to[k].b[i] = i <= k ? 0xFF : 0;
        }
    for (int r = 0; r < CUBE_ROWS; r++) {
        for (int i = 0; i < 2; i++) {
            old_rows[i][r][0] = 640;
            old_rows[i][r][1] = 0;
        }
    }
    initvect();
    for (int i = 0; i < 2; i++) {
        video_fill(0);
        video_set_border(0);
        cube_lines(0);
        video_flip();
        bb ^= 1;
    }
    want_flip = 0;
}

/* the part's own line table (and frame buffer use) back to the usual
 * layout for the next part, both buffers black (2026-12-06 hardware:
 * MINVBALL after PLZPART showed slanted lines: the cube's 324-byte rows) */
static void std_layout(void)
{
    if (flip_pending) {
        video_flip_wait();
        flip_pending = 0;
    }
    for (int k = 0; k < 2; k++) {
        video_fill(0);
        video_set_border(0);
        video_std_lines();
        video_flip();
    }
}

int plz_frame(u32 s)
{
    if (flip_pending) {
        video_flip_wait();
        flip_pending = 0;
        bb ^= 1;
    }
    if (pal_pending) {                  /* with the frame just shown */
        dac_upload();
        pal_pending = 0;
    }
#ifdef PART_PROF
    u16 t0 = frt_read();
#endif
#ifdef PLZ_DIAG
    dg_units = 0;
#endif
    switch (phase) {
    case P_WAIT:                        /* PLZ.C:80 */
        if (demo_musplus() < 0)
            return 0;
        plz_start();
        phase = P_PLZ;
        return 0;
    case P_PLZ:
        for (u32 i = 0; i < s; i++)
            copper2(i == 0);
        if ((s32)(SHARED->s_tick_count - mframe0) > timetable[ttptr]) {
            pal_op(OP_CLEAR, 0);            /* PLZ.C:91-105 */
            cop_drop = 1;
            cop_fadepal = pals[curpal++];
            ttptr++;
            for (int i = 0; i < 4; i++) {
                il[i] = inittable[ttptr][i];
                ik[i] = inittable[ttptr][4 + i];
            }
        }
        /* :106 (curpal == 5 in the original; C++:468 4, see the top) */
        if (curpal == 4 && cop_drop > 64) {
            cop_drop = 0;               /* :131 */
            phase = P_PLZ_END1;
        }
        plz_draw();
        break;
    case P_PLZ_END1:                    /* :131 one frame more */
        for (u32 i = 0; i < s; i++)
            copper2(i == 0);
        plz_draw();
        phase = P_PLZ_END2;
        break;
    case P_PLZ_END2:                    /* :132-133 LC 500, cop_plz 0 */
        for (u32 i = 0; i < s; i++)
            copper2(i == 0);
        pal_ops();
        lc = 500;
        cop_plz = 0;
        vect_start();                   /* VECT.C:114 */
        phase = P_VWAIT;
        return 0;                       /* (not measured: the table copy) */
    case P_VWAIT:                       /* :116 */
        if (demo_musplus() < 13)
            return 0;
        phase = P_VECT;
        armed = 0;
        steps_first = 1;
        return 0;
    case P_VECT:
        if (demo_musplus_reached(&armed, -5)) {   /* :119-120 */
            phase = P_DONE;
            std_layout();
            return 1;
        }
        page = (page + 1) % 6;          /* :121 swappage */
        frames += (int)s;               /* :122 */
        steps_first = 0;
        calculate();                    /* :125-127 */
        draw_frame((page & 1) ? 2 : 0);
        for (int i = 0; i < 768; i++)   /* :123 cop_pal = fpal (as it is */
            demo_dac[i] = fpal[i];      /* at the next copper2) */
        pal_pending = 1;
        break;
    default:
        return 1;
    }
#ifdef PART_PROF
    t_draw = (u16)(frt_read() - t0);
    if (t_draw > t_max)
        t_max = t_draw;
    if (phase == P_VECT) {              /* per scene, as drawn */
        if (t_draw > t_cube)
            t_cube = t_draw;
    } else if (t_draw > t_plz) {
        t_plz = t_draw;
    }
    if (t_draw > 12000)
        n_over++;
    if (want_flip) {
        if (phase != P_VECT)            /* overlay lines the plasma left */
            for (int y = 2; y < 56; y++)
                if (y < pj.j0 || y >= pj.j0 + pj.n) {
                    volatile u32 *d = (volatile u32 *)IMG_LINE(y);
                    for (int i = 0; i < IMG_W / 4; i++)
                        d[i] = 0;
                }
        char buf[40], *q = buf;
        q = text_str(q, "A"); q = text_udec(q, t_draw, 1);
        q = text_str(q, " X"); q = text_udec(q, t_max, 1);
        q = text_str(q, " F"); q = text_udec(q, SHARED->s_mix_late, 1);
        q = text_str(q, " U"); q = text_udec(q, SHARED->s_underruns, 1);
        q = text_str(q, "  ");          /* over the digits of before (the
                                         * cube does not clear the lines:
                                         * 2026-12-08 hardware U1 read U11) */
        text_draw(4, 2, buf);
#ifdef PLZ_DIAG
        {
            int sc = phase == P_VECT, m = sc ? (int)cj.cm : DG_MODE();
            if (sc != dg_scene) {
                dg_scene = sc;
                for (int i = 0; i < 4; i++)
                    dg_sum[i] = dg_n[i] = dg_max[i] = dg_mu[i] = dg_ck[i] = 0;
            }
            dg_shown++;
            if (!sc) {                  /* the plasma: F / S */
                dg_sum[m] += t_draw;
                dg_mu[m] += dg_units;
                dg_n[m]++;
                if (t_draw > dg_max[m])
                    dg_max[m] = t_draw;
            } else {                    /* the cube: the cells' way m */
                u32 uu = (u16)(dg_tb - dg_ta), nc = 0;
                for (int r = 0; r < CUBE_ROWS; r++)
                    for (int p = 0; p < cj.polys; p++) {
                        const cblock *b = &cj.b[cj.first[p]];
                        int k = cj.nb[p];
                        while (k && r >= b->y1) { b++; k--; }
                        if (!k || r < b->y0)
                            continue;
                        u32 d = (u32)(r - b->y0);
                        int x2 = (int)((u32)((u32)b->xx2 + d * (u32)b->ax2) >> 16 & 0xFFFF) >> 2;
                        int x1 = (int)((u32)((u32)b->xx1 + d * (u32)b->ax1) >> 16 & 0xFFFF) >> 2;
                        if (x1 < x2)    /* block_row draws nothing */
                            continue;
                        if (x2 < CUBE_X0 / 4)   /* the kept cells */
                            x2 = CUBE_X0 / 4;
                        if (x1 > (CUBE_X0 + CUBE_W) / 4 - 1)
                            x1 = (CUBE_X0 + CUBE_W) / 4 - 1;
                        if (x1 >= x2)
                            nc += (u32)(x1 - x2 + 1);
                    }
                dg_sum[m] += uu;
                dg_ck[m] += nc;
                dg_n[m]++;
                if (uu > dg_max[m])
                    dg_max[m] = uu;
            }
            for (int i = 0; i < 2; i++) {
                u32 n = dg_n[i] ? dg_n[i] : 1;
                q = buf;
                if (!sc) {
                    q = text_str(q, i ? "S" : "F");
                    q = text_udec(q, dg_sum[i] / n, 1);
                    q = text_str(q, " "); q = text_udec(q, dg_max[i], 1);
                    q = text_str(q, " M"); q = text_udec(q, dg_mu[i] / n, 1);
                } else {                /* lines below 3 are the cube's */
                    q = text_str(q, i ? "U" : "R");     /* R ways 0-3, U 0-3 */
                    for (int k = 0; k < 4; k++) {
                        u32 kk = dg_ck[k] / 1000, nn = dg_n[k] ? dg_n[k] : 1;
                        q = text_str(q, " ");
                        q = text_udec(q, i ? dg_sum[k] / nn : kk ? dg_sum[k] / kk : 0, 1);
                    }
                }
                q = text_str(q, "  ");  /* over the digits of before */
                text_draw(4, 2 + (1 + i) * TEXT_CH, buf);
            }
        }
#else
        q = buf;
        q = text_str(q, "P"); q = text_udec(q, t_plz, 1);
        q = text_str(q, " C"); q = text_udec(q, t_cube, 1);
        q = text_str(q, " O"); q = text_udec(q, n_over, 1);
        q = text_str(q, "  ");
        text_draw(4, 2 + TEXT_CH, buf);
#ifdef PLZ_SELFTEST
        /* a line of its own, left of the cube's cells */
        q = buf;
        q = text_str(q, "S"); q = text_udec(q, ST_BAD, 1);
        q = text_str(q, "/"); q = text_udec(q, ST_PAIRS, 1);
        text_draw(4, 2 + 2 * TEXT_CH, buf);
#endif
#endif
    }
#endif
    if (want_flip) {
        video_flip_request();
        flip_pending = 1;
        want_flip = 0;
    }
    return 0;
}
