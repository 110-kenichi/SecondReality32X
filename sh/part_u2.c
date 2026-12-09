/*
 * U2A (the ship flying out of the city after ALKU) and U2E (the city at
 * the end): the VISU scene player.
 * Original: reference/SecondReality/VISU/C/U2A.C and U2E.C (U2A.EXE /
 * U2E.EXE, linked with the VISU library: sh/visu.c). C++ version:
 * Parts/U2A/U2A.cpp, Parts/U2E/U2E.cpp ("C++:").
 *
 * ---- The original ----
 *
 * Both load the scene (U2x.00M: palette and the list of objects, a
 * repeated object number is a copy with its own matrices; U2x.001..: the
 * objects; U2x.0AB: the animation stream) and play the stream: each
 * stream frame changes the objects' matrices (r0) and on/off and ends
 * with the field of view. A drawn frame: background, every object that
 * is on: r = r0 by the camera, sorted by the z of its centre vertex (far
 * first), drawn (VISU.C vis_drawobject).
 * The copper routine (copper2, every 70 Hz retrace) counts syncframe and
 * shows the drawn pages in turn, each for its "frames" retraces; the
 * main loop draws into a free page (of 4), then advances the stream by
 * as many frames as it is late:
 *   U2A.C:327-336  avgrepeat = (avgrepeat + syncframe - currframe + 1) / 2,
 *                  repeat = max(1, avgrepeat) stream frames.
 *   U2E.C:435-444  repeat = max(0, syncframe - currframe + 1), the page
 *                  shown max(1, repeat) retraces; (repeat + 1) / 2 stream
 *                  frames, currframe + 2 each (the stream is at 35 Hz).
 * U2A.C: waits for the music (order > 10 and row > 46), palette = scene
 *   colours with 192..255 from U2ABG.UH, window 0..319 x 25..174, loop
 *   until the music (order > 11 and row > 54) or the stream's end, the 4
 *   pages to the background.
 * U2E.C: the DAC to white (33 steps of +2, colours 1..253), 16 frames,
 *   the letterbox (fadeset: rows 25..174 colours 253 / 254, the rest 0 /
 *   252), 16 frames, colours 1..252 to black and 253, 254 to white (33
 *   steps), palette = scene colours with 252, 255 black and 253, 254
 *   white, waits for the music (order > 18), the first loop round only
 *   sets the time (firstframe), clear to colour 255 instead of the
 *   background, objects named "?_..." drawn first (dist 1e9), "?s01" last
 *   while 1800 < currframe < 2200; ends at the stream's end; then 16 steps
 *   of +4 to white, written from DAC index 255 (each colour j gets the
 *   value of j + 1, colour 255 the value of 0; C++:497 the same).
 *
 * ---- Here ----
 *
 * The copper's bookkeeping (cl[], copperdelay, avgrepeat++ when no page
 * is ready, syncframe, deadlock) runs once per 70 Hz step (sh/demo.c: 7 / 6
 * a VBlank) as copper2 does per retrace, and the main loop waits for a
 * free page as the original. The 32X has 2 frame buffers: a drawn frame
 * is shown at the next VBlank (not after the pages before it). The time
 * the stream advances is the original's (syncframe - currframe).
 *
 * The music waits are "reached or passed" (AGENTS.md): U2A starts at
 * 11:47 and ends at 12:55, U2E starts at 19:00.
 */
#include "demo.h"
#include "video.h"
#include "work.h"
#include "visu.h"
#include "frt.h"
#include "vbl.h"
#include "text.h"

#define DATA_U2A    51          /* tools/make_data.py visu_scene */
#define DATA_U2ABG  52          /* U2ABG.UH: 16 header + 768 palette + 320x200 */
#define DATA_U2E    53

#define MAXOBJ      64          /* U2A 6, U2E 58 (U2x.00M) */

typedef struct {
    v_object *o;
    s32 dist;
    int index;
    int on;
} s_co;

typedef struct {
    u8 bg[64000];                       /* U2A: U2ABG.UH's picture; U2E:
                                           the slave's part of visu */
    u8 fpal[768];                       /* U2E.C fpal */
    v_object camobject;
    v_rmatrix cam;
    /* nobj each, after the struct (objs_alloc); then visu's work area
     * up to its code at the end of part_work (VISU_OVL_BYTES, sh/visu.h):
     * U2A's 6 objects leave room for both SH2s' lists */
    v_object *obj;
    v_rmatrix (*rm)[2];
    s_co *co;
    int *order;
    v_object **dobj;                    /* order's objects for visu_frame */
} u2_work;

#define OBJ_BYTES  (sizeof(v_object) + 2 * sizeof(v_rmatrix) + sizeof(s_co) +                     sizeof(int) + sizeof(v_object *))
#define VISU_ROOM(n) (PART_WORK_BYTES - VISU_OVL_BYTES - sizeof(u2_work) - (n) * OBJ_BYTES)
/* U2A (6 objects): both SH2s in visu's area; U2E (MAXOBJ at most): the
 * master's, the slave's in bg */
_Static_assert(VISU_ROOM(6) >= VISU_WORK_MIN, "part_work: U2A");
_Static_assert(VISU_ROOM(MAXOBJ) >= 1024 + VISU_CTX_BYTES + 8192, "part_work: U2E");

#define W ((u2_work *)part_work)

static const u8 *blob, *scene0, *stream0, *sp;
static int conum, nobj, ordernum, city, xit, fov, u2e;
static struct { int frames, ready; } cl[4];
static int clr, clw, deadlock, coppercnt, syncframe, currframe, copperdelay;
static int repeat, avgrepeat, firstframe;
static int phase, cnt, flip_pending, pal_pending;
#ifdef U2_FLASH
/* U2_FLASH: the events that could show a dark or torn frame. With
 * PART_PROF on the measurement lines 5..8 every frame; without, counted
 * only and shown on a screen of their own for about 6 s when U2A / U2E
 * end (the drawing as the normal ROM's). */
static u32 dg_fs, dg_pal;
static int dg_run;                      /* U2E's scene loop runs */
extern u32 visu_dg_flush, visu_dg_busy, visu_dg_inorder, visu_dg_redo;
void visu_dg_sample(void);
static u32 dg_last[6], dg_at[6];        /* count seen, stream frame of the last */
static void dg_line(int i, const char *a, u32 va, int na, const char *b,
                    u32 vb, int nb, const char *c, u32 vc, int nc);
static void dg_update(void);
static void dg_lines(int i);
#endif
#ifdef U2_LOOP
/* U2_LOOP (user instruction 2026-12-09: U2A over and over for the
 * measurement): after U2A's report, MUSIC0 from order 11 again and U2A
 * again; the counts add up over the rounds (not cleared) */
static u32 u2_loops;
static int u2_restarted;
#endif
#ifdef U2_FREEZE
/* U2_FREEZE (with U2_FLASH; 2026-12-09 user report: in U2A the picture
 * stopped for about 1 s, the two buffers shown in turn, then went on; at
 * random places, not every run): per drawn frame, a signature of every
 * 4th row of the back buffer before and after the drawing (Z: the same = the
 * drawing changed nothing; the longest run of such frames and its stream
 * frame), the back buffer's line table against the usual one (T), the
 * most VBlanks between two drawn frames (V). */
static u32 fz_same, fz_run, fz_runmax, fz_runat, fz_lt, fz_vmax, fz_last;
static u32 fz_prev_scene;
static u32 fz_rloop, fz_vloop;           /* U2_LOOP: round of the R / V maximum */
/* user instruction 2026-12-09: the stops (a run of 20 or more unchanged
 * frames, a gap of 50 or more VBlanks), how many and the last round */
#define FZ_R_STOP 20
#define FZ_V_STOP 50
static u32 fz_rn, fz_rlast, fz_vn, fz_vlast;
/* 2026-12-09 hardware (fzl): R 54, SR 3, V 11, M 0, T 0: frames drawn,
 * the back buffer as before.
 * User instruction 2026-12-09 (fzd): for the Z frames (the scene moved,
 * the back buffer's signature did not change) and the normal ones (moved,
 * changed), add up per frame: (1) polygon records in both lists, (2) fill
 * units the master / the slave did, (3) pixels the fill wrote, (4) right
 * after the drawing, a known value written to one pixel of the back
 * buffer and read back: not the same (and FEN / FS then), (5) VDIV calls
 * with divisor 0 (visu.c). The averages of both side by side; one set of
 * the first stop's first frame, one of the frame where the drawing came
 * back. U2_FZD: after that frame, the report stays (photo). */
extern u32 visu_fz_um, visu_fz_us, visu_fz_rec, visu_fz_wr, visu_fz_d0;
extern u32 visu_fz_sj, visu_fz_jkc[2], visu_fz_jkm[2];
#define FZ_JOB_N 11                     /* visu.c */
extern u32 visu_fz_job[2][FZ_JOB_N];
static u32 fz_jcur[2][FZ_JOB_N], fz_jcand[2][FZ_JOB_N], fz_jfirst[2][FZ_JOB_N],
           fz_jnorm[2][FZ_JOB_N];
static void fz_jcopy(u32 (*d)[FZ_JOB_N], u32 (*s)[FZ_JOB_N])
{
    for (int k = 0; k < 2; k++)
        for (int i = 0; i < FZ_JOB_N; i++)
            d[k][i] = s[k][i];
}
typedef struct { u32 rec, um, us, wr, pf, d0, fb; } fz_fr;
enum { FZ_Z, FZ_N };
static u32 fz_n[2], fz_srec[2], fz_sum[2], fz_sus[2], fz_swr[2], fz_spf[2], fz_sd0[2];
static u32 fz_pffb;                     /* FBCTL at the last probe miss */
static fz_fr fz_cand, fz_first, fz_back;
static int fz_have_first, fz_have_back;
#ifdef U2_FZD
static int fz_halt;
#endif
/* (4): one pixel of the back buffer (row 100, x 0): its value xor 0xFF
 * written, read back, the value put back; 1 = not read back */
static u32 fz_probe(u32 *fb)
{
    volatile u8 *p = IMG_LINE(100);
    u8 v = *p, r;
    *fb = MARS_VDP_FBCTL;
    *p = (u8)(v ^ 0xFF);
    r = *p;
    *p = v;
    return r != (u8)(v ^ 0xFF);
}
static void fz_add(int k, const fz_fr *f)
{
    fz_n[k]++;
    fz_srec[k] += f->rec;
    fz_sum[k] += f->um;
    fz_sus[k] += f->us;
    fz_swr[k] += f->wr >> 4;            /* 16 pixels (no u32 overflow) */
    fz_spf[k] += f->pf;
    fz_sd0[k] += f->d0;
    if (f->pf)
        fz_pffb = f->fb;
}
static u32 fz_sig(void)
{
    u32 s = 0;                          /* every 4th row, whole */
    for (int y = 1; y < IMG_H; y += 4) {
        const volatile u32 *p = (const volatile u32 *)IMG_LINE(y);
        for (int i = 0; i < IMG_W / 4; i++)
            s = s * 31 + p[i];
    }
    return s;
}
static void fz_lines_check(void)
{
    volatile u16 *fb = MARS_FRAMEBUFFER;
    for (int i = 0; i < DISP_H; i++) {
        int y = i - IMG_TOP;
        u32 byte = (y >= 0 && y < IMG_H) ? IMG_BYTE + (u32)y * IMG_W : BLACK_BYTE;
        if (fb[i] != (u16)(byte >> 1)) {
            fz_lt++;
            return;
        }
    }
}
#endif
#define fpal (W->fpal)
#define camobject (W->camobject)
#define cam (W->cam)

static inline u32 be32(const u8 *p)
{
    return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3];
}

static const u8 *file(int i)
{
    return blob + be32(blob + 4 + 8 * i);
}

static void zero_rm(v_rmatrix *r)
{
    s32 *p = (s32 *)r;
    for (u32 i = 0; i < sizeof *r / 4; i++)
        p[i] = 0;
}

/* U2A.C:147-219 (U2E.C:207-263) */
static void scene_load(void)
{
    scene0 = file(0);
    stream0 = file(1);
    city = scene0[15] == 'C' ? 1 : scene0[15] == 'R' ? 2 : 0;
    const s16 *ip = (const s16 *)(scene0 + be32(scene0 + 4));
    int d = conum = *ip++;
    for (int a = 0; a < nobj; a++) {
        W->co[a].o = 0;
        W->co[a].index = 0;
        W->co[a].on = 0;
        W->co[a].dist = 0;
    }
    for (int f = -1, c = 1; c < d && c < nobj; c++) {
        int e = *ip++;
        v_object *o = &W->obj[c];
        if (e > f) {
            f = e;
            visu_loadobject(o, file(1 + e));
            W->co[c].index = e;
        } else {
            int g;
            for (g = 0; g < c; g++)
                if (W->co[g].index == e)
                    break;
            W->co[c] = W->co[g];
            *o = *W->co[g].o;
        }
        o->r = &W->rm[c][0];
        o->r0 = &W->rm[c][1];
        zero_rm(o->r);
        zero_rm(o->r0);
        W->co[c].o = o;
        W->co[c].on = 0;
    }
    W->co[0].o = &camobject;
    camobject.r = &cam;
    camobject.r0 = &cam;
}

/* U2A.C:74-88 (one scene: U2x.0AA lists only 0AB) */
static void resetscene(void)
{
    sp = stream0;
    for (int a = 0; a < conum; a++) {
        zero_rm(W->co[a].o->r);
        zero_rm(W->co[a].o->r0);
    }
}

/* U2A.C:53-72 */
static s32 lsget(u32 f)
{
    s32 l = 0;
    switch (f & 3) {
    case 1:
        l = (s8)sp[0];
        sp += 1;
        break;
    case 2:
        l = sp[0] | (s32)(s8)sp[1] << 8;
        sp += 2;
        break;
    case 3:
        l = (s32)((u32)sp[0] | (u32)sp[1] << 8 | (u32)sp[2] << 16 | (u32)sp[3] << 24);
        sp += 4;
        break;
    }
    return l;
}

/* U2A.C:338-429: one stream frame */
static void parse_frame(void)
{
    int onum = 0;
    while (!xit) {
        int a = *sp++;
        if (a == 0xff) {
            a = *sp++;
            if (a <= 0x7f) {
                fov = a << 8;
                break;
            } else if (a == 0xff) {
                resetscene();
                xit = 1;
                continue;
            }
        }
        if ((a & 0xc0) == 0xc0) {
            onum = (a & 0x3f) << 4;
            a = *sp++;
        }
        onum = (onum & 0xff0) | (a & 0xf);
        if (onum < nobj)                /* (the original's co[] has 256) */
            switch (a & 0xc0) {
            case 0x80: W->co[onum].on = 1; break;
            case 0x40: W->co[onum].on = 0; break;
            }
        if (onum >= conum) {            /* return(3) */
            xit = 1;
            break;
        }
        v_rmatrix *r = W->co[onum].o->r0;
        u32 pflag = 0;
        switch (a & 0x30) {
        case 0x10: pflag = sp[0]; sp += 1; break;
        case 0x20: pflag = sp[0] | (u32)sp[1] << 8; sp += 2; break;
        case 0x30: pflag = sp[0] | (u32)sp[1] << 8 | (u32)sp[2] << 16; sp += 3; break;
        }
        r->x += lsget(pflag);
        r->y += lsget(pflag >> 2);
        r->z += lsget(pflag >> 4);
        if (pflag & 0x40) {             /* word matrix */
            for (int b = 0; b < 9; b++)
                if (pflag & (0x80 << b))
                    r->m[b] += lsget(2);
        } else {                        /* byte matrix */
            for (int b = 0; b < 9; b++)
                if (pflag & (0x80 << b))
                    r->m[b] += lsget(1);
        }
    }
}

/* copper2 (U2A.C:105-133), one 70 Hz retrace */
static void copper2(void)
{
    syncframe++;
    for (int i = 0; i < 4; i++)
        if (cl[i].ready == 2)
            cl[i].ready = 0;
    deadlock++;
    coppercnt++;
    if (copperdelay > 0)
        copperdelay--;
    if (copperdelay > 0)
        return;
    copperdelay = 0;
    if (cl[clr].ready) {
        cl[(clr - 1) & 3].ready = 2;
        copperdelay = cl[clr].frames;
        clr = (clr + 1) & 3;
    } else
        avgrepeat++;
}

/* U2A.C:284-324 / U2E.C:393-432 */
static void draw_frame(void)
{
    visu_cameraangle((u16)fov);
    ordernum = 0;
    for (int a = 1; a < conum; a++)
        if (W->co[a].on) {
            W->order[ordernum++] = a;
            v_object *o = W->co[a].o;
            *o->r = *o->r0;
            visu_applyrmatrix(o->r, &cam);
            int b = o->pl[0][1];        /* center vertex */
            if (!u2e)
                W->co[a].dist = visu_singlez(b, o->v0, o->r);
            else {
                if (o->name[1] == '_')
                    W->co[a].dist = 1000000000;
                else
                    W->co[a].dist = visu_singlez(b, o->v0, o->r);
                if (currframe > 900 * 2 && currframe < 1100 * 2)
                    if (o->name[1] == 's' && o->name[2] == '0' && o->name[3] == '1')
                        W->co[a].dist = 1;
            }
        }
    if (!u2e) {                         /* U2A.C:301-310 */
        if (city == 1) {
            W->co[2].dist = 1000000000;
            W->co[7].dist = 1000000000;
            W->co[13].dist = 1000000000;
        }
        if (city == 2)
            W->co[14].dist = 1000000000;
    }
    for (int a = 0; a < ordernum; a++) {
        int c = W->order[a];
        s32 dis = W->co[c].dist;
        int b;
        for (b = a - 1; b >= 0 && dis > W->co[W->order[b]].dist; b--)
            W->order[b + 1] = W->order[b];
        W->order[b + 1] = c;
    }
    for (int a = 0; a < ordernum; a++)
        W->dobj[a] = W->co[W->order[a]].o;
    if (u2e)                            /* vid_clear255 */
        visu_frame(0, 1, 255, W->dobj, (u32)ordernum);
    else                                /* vid_clearbg(bg): in the units */
        visu_frame(W->bg, 0, 0, W->dobj, (u32)ordernum);
#ifdef U2_FLASH
    visu_dg_sample();
    dg_update();
#endif
}

static void present(void)
{
    video_flip_request();
    flip_pending = 1;
}

#ifdef U2_FLASH
static void dg_line(int i, const char *a, u32 va, int na, const char *b,
                    u32 vb, int nb, const char *c, u32 vc, int nc)
{
    char buf[24], *q = buf;
    q = text_str(q, a); q = text_udec(q, va, na);
    if (b) { q = text_str(q, b); q = text_udec(q, vb, nb); }
    if (c) { q = text_str(q, c); q = text_udec(q, vc, nc); }
    text_draw(4, 2 + i * TEXT_CH, buf);
}

/* after each drawn frame: the counts, the stream frame of each change */
static void dg_update(void)
{
    u32 v[6] = { visu_dg_inorder, visu_dg_redo, visu_dg_flush,
                 visu_dg_busy, dg_fs, dg_pal };
    for (int i = 0; i < 6; i++)
        if (v[i] != dg_last[i]) {
            dg_last[i] = v[i];
            dg_at[i] = (u32)currframe / 2;
        }
}

/* rows i..i+3: I units in order / K redraws, S list flushes / B slave in
 * a unit after the frame, M shown buffer not the chosen one / P palette
 * uploads in U2E's scene; the last row: K B P's last stream frames */
static void dg_lines(int i)
{
    u32 *v = dg_last, *at = dg_at;
    dg_line(i, "I", v[0], 4, "/", at[0], 4, " K", v[1], 3);
    dg_line(i + 1, "S", v[2], 4, "/", at[2], 4, " B", v[3], 3);
    dg_line(i + 2, "M", v[4], 3, "/", at[4], 4, " P", v[5], 3);
    dg_line(i + 3, "K", at[1], 4, " B", at[3], 4, " P", at[5], 4);
}

#ifndef PART_PROF
/* the screen at the part's end: black, the lines in white, both buffers;
 * returns 1 after about 6 s (420 70 Hz steps) */
#ifdef U2_FREEZE
/* page 2 (11 rows of 26 characters, sh/text.h: 12x18 cells, 200 rows) */
static void fz_txt(int i, char *buf)
{
    text_draw(4, 2 + i * TEXT_CH, buf);
}
static char *fz_kv(char *q, const char *k, u32 v, int n)
{
    q = text_str(q, k);
    return text_udec(q, v, n);
}
static u32 fz_avg(u32 s, int k)
{
    return fz_n[k] ? s / fz_n[k] : 0;
}
static void fz_frame_rows(int i, const char *h, const fz_fr *f, int have)
{
    char buf[32], *q = buf;
    fz_fr z = { 0, 0, 0, 0, 0, 0, 0 };
    if (!have)
        f = &z;
    q = text_str(q, h);
    q = fz_kv(q, " R", f->rec, 4);
    q = fz_kv(q, " U", f->um, 2);
    q = fz_kv(q, "/", f->us, 2);
    q = fz_kv(q, " D", f->d0, 3);
    fz_txt(i, buf);
    q = buf;
    q = text_str(q, h);
    q = fz_kv(q, " W", f->wr, 6);
    q = fz_kv(q, " P", f->pf, 1);
    q = fz_kv(q, " E", (f->fb >> 1) & 1, 1);       /* FEN */
    q = fz_kv(q, " S", f->fb & 1, 1);              /* FS */
    fz_txt(i + 1, buf);
}
static void fz_page2(void)
{
    char buf[32], *q;
    q = buf;
#ifdef U2_LOOP
    q = fz_kv(q, "P2 LOOP", u2_loops + 1, 3);
#else
    q = text_str(q, "P2");
#endif
    q = fz_kv(q, " SR", fz_rn, 3);
    fz_txt(0, buf);
    q = fz_kv(buf, "FR Z", fz_n[FZ_Z], 5);
    q = fz_kv(q, " N", fz_n[FZ_N], 6);
    fz_txt(1, buf);
    q = fz_kv(buf, "REC Z", fz_avg(fz_srec[FZ_Z], FZ_Z), 4);
    q = fz_kv(q, " N", fz_avg(fz_srec[FZ_N], FZ_N), 4);
    fz_txt(2, buf);
    q = fz_kv(buf, "UM Z", fz_avg(fz_sum[FZ_Z], FZ_Z), 2);
    q = fz_kv(q, " N", fz_avg(fz_sum[FZ_N], FZ_N), 2);
    q = fz_kv(q, " US Z", fz_avg(fz_sus[FZ_Z], FZ_Z), 2);
    q = fz_kv(q, " N", fz_avg(fz_sus[FZ_N], FZ_N), 2);
    fz_txt(3, buf);
    q = fz_kv(buf, "WR Z", fz_avg(fz_swr[FZ_Z], FZ_Z) * 16, 6);
    q = fz_kv(q, " N", fz_avg(fz_swr[FZ_N], FZ_N) * 16, 6);
    fz_txt(4, buf);
    q = fz_kv(buf, "PF Z", fz_spf[FZ_Z], 5);
    q = fz_kv(q, " N", fz_spf[FZ_N], 5);
    q = fz_kv(q, " E", (fz_pffb >> 1) & 1, 1);
    q = fz_kv(q, " S", fz_pffb & 1, 1);
    fz_txt(5, buf);
    q = fz_kv(buf, "D0 Z", fz_sd0[FZ_Z], 5);
    q = fz_kv(q, " N", fz_sd0[FZ_N], 5);
    fz_txt(6, buf);
    fz_frame_rows(7, "1ST", &fz_first, fz_have_first);
    fz_frame_rows(9, "END", &fz_back, fz_have_back);
    (void)q;
}
/* pages 3 / 4: the hand-over values of the first stop's first frame /
 * of the last normal frame before it; per job (G objects, F fill units)
 * 4 rows: MT the master's tag, SQ / ST the slave's job number (low 16
 * bits) and tag; L / H / F split_lo / hi / from as tag/number; K the
 * slave's job_kind, O / U objects / units it did; D s_job_done, M m_job
 * (low 16 bits). The last rows: the slave's U2 jobs, JKC / JKM job_kind
 * (cached / cache-through) not the job's a, G / F */
static char *fz_tn(char *q, const char *k, u32 v)
{
    q = fz_kv(q, k, v >> 16, 5);
    return fz_kv(q, "/", v & 0xFFFF, 2);
}
static void fz_page_job(const char *h, u32 (*j)[FZ_JOB_N])
{
    char buf[32], *q;
    q = text_str(buf, h);
    fz_txt(0, buf);
    for (int k = 0; k < 2; k++) {
        const u32 *r = j[k];
        const char *g = k ? "F" : "G";
        int y = 1 + k * 4;
        q = text_str(buf, g);
        q = fz_kv(q, " MT", r[0], 5);
        q = fz_kv(q, " SQ", r[6] & 0xFFFF, 5);
        q = fz_kv(q, " ST", r[7], 5);
        fz_txt(y, buf);
        q = text_str(buf, g);
        q = fz_tn(q, " L", r[1]);
        q = fz_tn(q, " H", r[2]);
        fz_txt(y + 1, buf);
        q = text_str(buf, g);
        q = fz_tn(q, " F", r[3]);
        q = fz_kv(q, " K", r[8], 1);
        q = fz_kv(q, " O", r[9], 2);
        q = fz_kv(q, " U", r[10], 2);
        fz_txt(y + 2, buf);
        q = text_str(buf, g);
        q = fz_kv(q, " D", r[4] & 0xFFFF, 5);
        q = fz_kv(q, " M", r[5] & 0xFFFF, 5);
        fz_txt(y + 3, buf);
    }
#define FZ_CT(v) (*(volatile u32 *)CACHE_THROUGH(&(v)))
    q = fz_kv(buf, "SJ", FZ_CT(visu_fz_sj), 7);
    fz_txt(9, buf);
    q = fz_kv(buf, "JKC", FZ_CT(visu_fz_jkc[0]), 3);
    q = fz_kv(q, "/", FZ_CT(visu_fz_jkc[1]), 3);
    q = fz_kv(q, " JKM", FZ_CT(visu_fz_jkm[0]), 3);
    q = fz_kv(q, "/", FZ_CT(visu_fz_jkm[1]), 3);
    fz_txt(10, buf);
#undef FZ_CT
    (void)q;
}
static int page;
#endif

static int dg_report(u32 steps70, int e)
{
    static u32 t;
    static int shown;
    if (shown < 2) {
        static const u16 pal[3] = { 0, COLOR(31, 31, 31), 0 };
        if (!shown)
            t = 0;
        video_fill(0);
        video_set_border(0);
        video_set_palette(pal, 0, 3);
#ifdef U2_FREEZE
        if (!page) {
#else
        {
#endif
#ifdef U2_LOOP
#ifdef U2_FZD
        if (fz_halt)                    /* after "A0 LOOP000 " */
            text_draw(4 + 11 * TEXT_CW, 2, "HALT");
#endif
        dg_line(0, e ? "E" : "A", 0, 0, " LOOP", u2_loops + 1, 3, 0, 0, 0);   /* this round */
#else
        dg_line(0, e ? "E" : "A", 0, 0, 0, 0, 0, 0, 0, 0);
#endif
        dg_lines(1);
#ifdef U2_FREEZE
        dg_line(5, "Z", fz_same, 4, " R", fz_runmax, 3, "/", fz_runat, 4);
        dg_line(6, "T", fz_lt, 3, " V", fz_vmax, 3, 0, 0, 0);
#ifdef U2_LOOP
        dg_line(7, "RL", fz_rloop, 3, " VL", fz_vloop, 3, 0, 0, 0);    /* their rounds */
        dg_line(8, "SR", fz_rn, 3, " LAST", fz_rlast, 3, 0, 0, 0);    /* stops: R >= 20 */
        dg_line(9, "SV", fz_vn, 3, " LAST", fz_vlast, 3, 0, 0, 0);    /* stops: V >= 50 */
#endif
#endif
        }
#ifdef U2_FREEZE
        else if (page == 1)
            fz_page2();
        else if (page == 2)
            fz_page_job("P3 1ST STOP FRAME", fz_jfirst);
        else
            fz_page_job("P4 NORMAL FRAME", fz_jnorm);
#endif
        present();
        shown++;
        return 0;
    }
    t += steps70;
    if (t < 420)
        return 0;
    shown = 0;
#ifdef U2_FREEZE
    page = page == 3 ? 0 : page + 1;    /* pages 1..4, (U2_FZD halted: again) */
    if (page)
        return 0;
#ifdef U2_FZD
    if (fz_halt)
        return 0;
#endif
#endif
    return 1;
}
#endif
#endif

#ifdef PART_PROF
extern u32 visu_prof_fill, visu_prof_units, visu_prof_xf, visu_prof_clr,
           visu_prof_geo, visu_prof_sobj, visu_prof_words, visu_prof_redo;
/* FRT ticks as 32 bits (sh/vbl.h vbl_ticks32, about 12000 a VBlank) and
 * VBlanks: this frame (R, RV) and the most (X, XV) */
static u32 prof_r, prof_rv, prof_x, prof_xv;
static u32 prof_xg, prof_xp, prof_xc, prof_xf, prof_xt, prof_xo, prof_xn;  /* of the X frame */
#ifdef U2_DIAG
extern u32 visu_diag_recs, visu_diag_rows, visu_diag_area, visu_diag_garea;
extern u32 visu_diag_g[4], visu_diag_f[2], visu_diag_fill_at, visu_diag_geo_at,
           visu_diag_fill_bytes;
static u32 prof_xd[6];
#endif
/* (lines of 20 characters at most: the text is cut at x 320)
 * 1: R this frame, V its VBlanks, F currframe; 2: X the most, V, F its
 * currframe; 3: G drawing the objects (both SH2s), P filling (both);
 * 4: C waiting for the clear, U the slave's units (of 25), O the
 * slave's objects / all; 5: T rotating / projecting (master), K frames
 * drawn again, L most list words; 6, 7: the X frame's G P, T and O / all
 * (C: 0 now, the clear is in the fill units) */
static void prof_line(int i, const char *a, u32 va, int na, const char *b,
                      u32 vb, int nb, const char *c, u32 vc, int nc)
{
    char buf[24], *q = buf;
    q = text_str(q, a); q = text_udec(q, va, na);
    if (b) { q = text_str(q, b); q = text_udec(q, vb, nb); }
    if (c) { q = text_str(q, c); q = text_udec(q, vc, nc); }
    text_draw(4, 2 + i * TEXT_CH, buf);
}

static void prof_show(void)
{
    if (prof_r > prof_x) {
        prof_x = prof_r;
        prof_xv = prof_rv;
        prof_xg = visu_prof_geo;
        prof_xp = visu_prof_fill;
        prof_xc = visu_prof_clr;
        prof_xf = (u32)currframe;
        prof_xt = visu_prof_xf;
        prof_xo = visu_prof_sobj;
        prof_xn = (u32)ordernum;
#ifdef U2_DIAG
        for (int i = 0; i < 4; i++)
            prof_xd[i] = visu_diag_g[i];
        prof_xd[4] = visu_diag_f[0];
        prof_xd[5] = visu_diag_f[1];
#endif
    }
    prof_line(0, "R", prof_r, 7, " V", prof_rv, 2, " F", (u32)currframe, 5);
    prof_line(1, "X", prof_x, 7, " V", prof_xv, 2, " F", prof_xf, 5);
    prof_line(2, "G", visu_prof_geo, 7, " P", visu_prof_fill, 7, 0, 0, 0);
#ifdef U2_DIAG
    {   /* 4: U, O, where the fill (F) and the object (G) code runs: S
         * SDRAM, R ROM; Z the fill code's bytes (in the 10 lines a CRT
         * shows, 20 characters) */
        char buf[24], *q = buf;
        u32 fa = visu_diag_fill_at >> 24 & 0xDF, ga = visu_diag_geo_at >> 24 & 0xDF;
        q = text_str(q, "U"); q = text_udec(q, visu_prof_units, 2);
        q = text_str(q, " O"); q = text_udec(q, visu_prof_sobj, 2);
        q = text_str(q, " F");
        q = text_str(q, fa == 0x06 ? "S" : fa == 0x02 ? "R" : "-");
        q = text_str(q, " G");
        q = text_str(q, ga == 0x06 ? "S" : ga == 0x02 ? "R" : "-");
        q = text_str(q, " Z"); q = text_udec(q, visu_diag_fill_bytes, 5);
        text_draw(4, 2 + 3 * TEXT_CH, buf);
    }
#else
    prof_line(3, "C", visu_prof_clr, 6, " U", visu_prof_units, 2, " O", visu_prof_sobj, 2);
#endif
#ifdef U2_FLASH
    /* events (count and the stream frame, currframe / 2, of the last):
     * 4: I units done in order (too many ranges / polygons), K frames
     * drawn again by the master; 5: S list flushes, B the slave still in
     * a unit after the frame; 6: M the shown buffer not the chosen one
     * as a frame starts, P palette uploads while the scene runs */
    dg_lines(4);
#else
    prof_line(4, "T", visu_prof_xf, 6, " K", visu_prof_redo, 3, " L", visu_prof_words, 5);
    prof_line(5, "G", prof_xg, 7, " P", prof_xp, 7, 0, 0, 0);
    prof_line(6, "T", prof_xt, 6, " O", prof_xo, 2, "/", prof_xn, 2);
#endif
#ifdef U2_DIAG
    /* the X frame, FRT ticks of both SH2s together: 8: A rotate /
     * project, B hidden / light; 9: C clip, D list (and chains); 10: E
     * the fill units */
    {
        prof_line(7, "A", prof_xd[0], 7, " B", prof_xd[1], 7, 0, 0, 0);
        prof_line(8, "C", prof_xd[2], 7, " D", prof_xd[3], 7, 0, 0, 0);
        prof_line(9, "E", prof_xd[4], 7, 0, 0, 0, 0, 0, 0);
        visu_diag_recs = visu_diag_rows = visu_diag_area = visu_diag_garea = 0;
    }
#endif
}
#endif

/* one round of the main loop after the wait for a free page: returns 1
 * when the loop has ended (xit) */
static int loop_round(void)
{
    int drew = 0;
    if (!u2e || !firstframe) {
#ifdef U2_FLASH
        if (video_fs_mismatch())
            dg_fs++;
#endif
#ifdef PART_PROF
        u32 v0, p0 = vbl_ticks32(&v0);
#endif
#ifdef U2_FREEZE
        u32 now = g_vbl.count;
        if (fz_last && now - fz_last >= FZ_V_STOP) {
            fz_vn++;
#ifdef U2_LOOP
            fz_vlast = u2_loops + 1;
#endif
        }
        if (fz_last && now - fz_last > fz_vmax) {
            fz_vmax = now - fz_last;
#ifdef U2_LOOP
            fz_vloop = u2_loops + 1;
#endif
        }
        fz_last = now;
        fz_lines_check();
        u32 s0 = fz_sig();
        /* the scene this frame draws: the camera and every shown
         * object's matrix; a frame of the same scene as the last may
         * leave the buffer as it was, so only frames whose scene
         * changed are counted */
        u32 sc = 0;
        for (int k = 0; k < 12; k++)
            sc = sc * 31 + (u32)((const s32 *)&cam)[k];
        for (int a = 1; a < conum; a++)
            if (W->co[a].on) {
                const s32 *m = (const s32 *)W->co[a].o->r0;
                sc = sc * 31 + (u32)a;
                for (int k = 0; k < 12; k++)
                    sc = sc * 31 + (u32)m[k];
            }
        int moved = sc != fz_prev_scene;
        fz_prev_scene = sc;
#endif
        draw_frame();
        drew = 1;
#ifdef U2_FREEZE
        int same = fz_sig() == s0;
        fz_fr f;
        f.rec = visu_fz_rec;
        f.um = visu_fz_um;
        f.us = visu_fz_us;
        f.wr = visu_fz_wr;
        f.d0 = visu_fz_d0;
        f.pf = fz_probe(&f.fb);
        fz_jcopy(fz_jcur, visu_fz_job);
        if (moved && !same && !fz_have_first)
            fz_jcopy(fz_jnorm, fz_jcur);   /* the last normal frame before the stop */
        if (moved)
            fz_add(same ? FZ_Z : FZ_N, &f);
        if (moved && !same && fz_have_first && !fz_have_back) {
            fz_back = f;                /* the drawing came back */
            fz_have_back = 1;
#ifdef U2_FZD
            fz_halt = 1;
#endif
        }
        if (moved && same) {
            fz_same++;
            if (!fz_run) {
                fz_cand = f;            /* a run's first frame */
                fz_jcopy(fz_jcand, fz_jcur);
            }
            if (fz_run + 1 == FZ_R_STOP) {  /* once a run */
                if (!fz_have_first) {
                    fz_jcopy(fz_jfirst, fz_jcand);
                    fz_first = fz_cand;
                    fz_have_first = 1;
                }
                fz_rn++;
#ifdef U2_LOOP
                fz_rlast = u2_loops + 1;
#endif
            }
            if (++fz_run > fz_runmax) {
                fz_runmax = fz_run;
                fz_runat = (u32)currframe / 2;
#ifdef U2_LOOP
                fz_rloop = u2_loops + 1;
#endif
            }
        } else if (moved) {
            fz_run = 0;
        }
#endif
#ifdef PART_PROF
        u32 v1;
        prof_r = vbl_ticks32(&v1) - p0;
        prof_rv = v1 - v0;
        prof_show();
#endif
    } else {
        syncframe = 0;
        firstframe = 0;
        coppercnt = 1;
    }
    if (!u2e) {                         /* U2A.C:327-335 */
        avgrepeat = (avgrepeat + (syncframe - currframe) + 1) / 2;
        repeat = avgrepeat;
        if (repeat < 1) repeat = 1;
        cl[clw].frames = repeat;
        cl[clw].ready = 1;
        clw = (clw + 1) & 3;
        currframe += repeat;
    } else {                            /* U2E.C:435-444 */
        int a = syncframe - currframe;
        repeat = a + 1;
        if (repeat < 0) repeat = 0;
        cl[clw].frames = repeat == 0 ? 1 : repeat;
        cl[clw].ready = 1;
        clw = (clw + 1) & 3;
        repeat = (repeat + 1) / 2;
        currframe += repeat * 2;
    }
    while (repeat-- && !xit)
        parse_frame();
    if (drew)
        present();
    deadlock = 0;                       /* the next round starts */
    return xit;
}

/* the wait for a free page (U2A.C:279-282): 1 while waiting */
static int page_wait(void)
{
    return cl[clw].ready && !(deadlock > 16);
}

static void loop_start(void)
{
#ifdef U2_FREEZE
    fz_last = 0;                        /* V: only between drawn frames */
#endif
    xit = 0;
    coppercnt = 0;
    syncframe = 0;
    avgrepeat = 1;
    cl[0].ready = 0;
    cl[1].ready = 0;
    cl[2].ready = 0;
    cl[3].ready = 1;
    deadlock = 0;
}

/* the object arrays for the scene's objects (U2A.C:147 conum, at most
 * MAXOBJ) after the struct; returns the rest's start */
static u8 *objs_alloc(void)
{
    const u8 *s = file(0);
    int n = *(const s16 *)(s + be32(s + 4));
    nobj = n < MAXOBJ ? n : MAXOBJ;
    u8 *p = (u8 *)(W + 1);
    W->obj = (v_object *)p;        p += nobj * sizeof(v_object);
    W->rm = (v_rmatrix (*)[2])p;   p += nobj * 2 * sizeof(v_rmatrix);
    W->co = (s_co *)p;             p += nobj * sizeof(s_co);
    W->order = (int *)p;           p += nobj * sizeof(int);
    W->dobj = (v_object **)p;      p += nobj * sizeof(v_object *);
    return (u8 *)(((u32)p + 3) & ~3u);
}

static void common_init(int e)
{
    u2e = e;
    blob = demo_data(e ? DATA_U2E : DATA_U2A, 0);
    u8 *v = objs_alloc();
    u32 vb = (u32)((u8 *)part_work + PART_WORK_BYTES - VISU_OVL_BYTES - v);
    if (e)                              /* U2E: bg is not used */
        visu_init(v, vb, W->bg, sizeof W->bg);
    else
        visu_init(v, vb, 0, 0);
    visu_fb = IMG_LINE(0);
    scene_load();
    resetscene();
    /* the original's statics as the EXE starts */
    for (int i = 0; i < 4; i++)
        cl[i].frames = cl[i].ready = 0;
    clr = clw = deadlock = coppercnt = syncframe = currframe = 0;
    copperdelay = 16;
    repeat = avgrepeat = 0;
    firstframe = 1;
    fov = 0;
    xit = 0;
    phase = 0;
    cnt = 0;
    flip_pending = pal_pending = 0;
#ifdef PART_PROF
    prof_x = 0;
#endif
}

static void top_of_frame(void)
{
    if (flip_pending) {
        video_flip_wait();
        flip_pending = 0;
    }
#ifdef U2_FLASH
    if (pal_pending && dg_run)
        dg_pal++;
#endif
    if (pal_pending) {
        demo_dac_upload();
#ifdef PART_PROF
        static const u16 tp[2] = { COLOR(31, 31, 31), COLOR(0, 0, 8) };
        video_set_palette(tp, PAL_TEXT_FG, 2);
#endif
        pal_pending = 0;
    }
}

/* ================= U2A ================= */

enum { A_WAIT, A_RUN, A_END1, A_END2, A_DONE };

/* No clear between ALKU and U2A (user 2026-12-09: "the screen need not be
 * cleared"; the original's vid_init(3) -> m1o_init, VISU/AVIDM1.ASM:71-96,
 * clears nothing, U2A.C:242-247; C++ U2A.cpp:160 clears). ALKU's last
 * picture (both buffers, colours 0..63, ALKU's palette = U2ABG.UH's,
 * measured equal 2026-12-09) stays until U2A's first frame. U2A's palette
 * has the scene's colours at 0..63 and U2ABG's at 192..255 (U2A.C:152), so
 * the picture's pixels are moved to 192..255 first, with 0..63 still
 * showing U2ABG's colours meanwhile: nothing on the screen changes. */
static int keep_done;
static void keep_alku(void)
{
    u8 save[192];
    for (int i = 0; i < 192; i++) {
        save[i] = demo_dac[i];
        demo_dac[i] = demo_dac[192 * 3 + i];
    }
    demo_dac_upload();
    for (int k = 0; k < 2; k++) {
        volatile u32 *d = (volatile u32 *)IMG_LINE(0);
        for (int i = 0; i < IMG_W * IMG_H / 4; i++)
            d[i] |= 0xC0C0C0C0;
        video_flip();
    }
    for (int i = 0; i < 192; i++)
        demo_dac[i] = save[i];
}

void u2a_init(void)
{
    common_init(0);
    const u8 *bg = demo_data(DATA_U2ABG, 0);
    for (int i = 0; i < 64000; i += 4)
        *(u32 *)&W->bg[i] = *(const u32 *)&bg[16 + 768 + i];
    /* U2A.C:152: the scene's colours 192..255 = U2ABG.UH's 0..63 */
    for (int i = 0; i < 768; i++)
        demo_dac[i] = scene0[16 + i];
    for (int i = 0; i < 64 * 3; i++)
        demo_dac[192 * 3 + i] = bg[16 + i];
    keep_done = 0;
}

int u2a_frame(u32 steps70)
{
    top_of_frame();
    switch (phase) {
    case A_WAIT:
        if (!keep_done) {
            keep_alku();
            keep_done = 1;
        }
        if (!demo_mus_reached(11, 47))      /* U2A.C:229-240 */
            return 0;
        /* vid_init(3) (no mode set), the palette, the window: :242-247.
         * C++:160 clears the screen; the original keeps the pages (here
         * too, keep_alku) */
        visu_window(0, 319, 25, 174, 512, 9999999);
        video_set_border(0);
        pal_pending = 1;
        loop_start();
        phase = A_RUN;
        return 0;
    case A_RUN:
        for (u32 s = 0; s < steps70; s++)
            copper2();
        if (demo_mus_reached(12, 55))       /* U2A.C:269-276 */
            xit = 1;
        if (!xit) {
            if (page_wait())
                return 0;
            loop_round();
#ifdef U2_FZD
            /* user instruction 2026-12-09: the numbers as soon as a stop
             * (and the frame drawn again after it) is recorded, not at the
             * round's end */
            if (fz_halt)
                phase = A_END2;
#endif
            return 0;
        }
        /* U2A.C:432-441: all pages to the background */
        demo_draw_picture(W->bg);
        present();
        phase = A_END1;
        return 0;
    case A_END1:
        demo_draw_picture(W->bg);
        video_set_border(0);
        present();
        phase = A_END2;
        return 0;
    default:
#if defined(U2_FLASH) && !defined(PART_PROF)
#ifdef U2_LOOP
        /* the music back to U2A's start as the report begins (MUSIC0
         * order 11; U2A draws from row 47, U2A.C:229-240), so its wait
         * runs under the report */
#ifdef U2_FZD
        /* user instruction 2026-12-09: no report at a round's end; only
         * after a stop and the frame drawn again (HALT, stays) */
        if (!fz_halt) {
            demo_music(0, 11);
            u2_loops++;
            u2a_init();
            phase = A_WAIT;
            return 0;
        }
#endif
        if (!u2_restarted) {
            u2_restarted = 1;
            demo_music(0, 11);
        }
        if (dg_report(steps70, 0)) {
            u2_loops++;
            u2_restarted = 0;
            u2a_init();
            phase = A_WAIT;
        }
        return 0;
#else
        return dg_report(steps70, 0);
#endif
#else
        return 1;
#endif
    }
}

/* ================= U2E ================= */

enum { E_FADE1, E_HOLD1, E_SET1, E_SET2, E_HOLD2, E_FADE2, E_WAITMUS, E_RUN,
       E_FADEOUT, E_DONE };

/* fadeset (U2E.C:145-184) as a 320-byte line: pixels 0..67 (bytes 0..16
 * of the 4 planes), 68..252 (bytes 17..63, byte 63 only plane 0), 253..255
 * (byte 63, planes 1..3), 256..319 (bytes 64..79). Rows 0..24: the last
 * memset is at y * 80 + 252, not + 64 (rows y + 3, bytes 12..27, which
 * the rows after write again): pixels 256..319 stay as they were. */
static void fadeset(void)
{
    for (int y = 0; y < 200; y++) {
        volatile u8 *p = IMG_LINE(y);
        int mid = y >= 25 && y < 175;
        u8 a = mid ? 254 : 0, b = mid ? 253 : 252;
        for (int x = 0; x < 68; x++) p[x] = a;
        for (int x = 68; x < 253; x++) p[x] = b;
        for (int x = 253; x < 256; x++) p[x] = a;
        if (y >= 25)
            for (int x = 256; x < 320; x++) p[x] = a;
    }
    video_set_border(0);                /* the overscan: colour 0 */
}

void u2e_init(void)
{
    common_init(1);
    /* U2E.C:198-205, 273-287: from a graphics mode (the part before):
     * fpal = the DAC; else (the first part here) mode set (DAC black,
     * the screen 0), fpal colour 0 black, 1..63 white, the rest black */
    if (!demo_first)
        for (int a = 0; a < 768; a++)
            fpal[a] = demo_dac[a];
    else {
        for (int a = 0; a < 768; a++) {
            fpal[a] = 0;
            demo_dac[a] = 0;
        }
        for (int a = 3; a < 64 * 3; a++)
            fpal[a] = 63;
        video_fill(0);
        demo_dac_upload();
        present();
    }
}

int u2e_frame(u32 steps70)
{
    top_of_frame();
    switch (phase) {
    case E_FADE1:                       /* U2E.C:289-296: 33 steps */
        for (u32 s = 0; s < steps70 && cnt < 33; s++, cnt++)
            for (int a = 3; a < 768 - 6; a++) {
                fpal[a] += 2;
                if (fpal[a] > 63) fpal[a] = 63;
            }
        for (int a = 0; a < 768; a++)
            demo_dac[a] = fpal[a];
        pal_pending = 1;
        if (cnt >= 33) {
            phase = E_HOLD1;
            cnt = 0;
        }
        return 0;
    case E_HOLD1:                       /* :298-301 */
    case E_HOLD2:                       /* :315-318 */
        cnt += steps70;
        if (cnt >= 16) {
            phase = phase == E_HOLD1 ? E_SET1 : E_FADE2;
            cnt = 0;
        }
        return 0;
    case E_SET1:                        /* :303-313: page 0, then the rest */
        fadeset();
        present();
        phase = E_SET2;
        return 0;
    case E_SET2:
        fadeset();
        present();
        phase = E_HOLD2;
        return 0;
    case E_FADE2:                       /* :320-335 */
        for (u32 s = 0; s < steps70 && cnt < 33; s++, cnt++) {
            for (int a = 3; a < 768 - 9; a++) {
                fpal[a] -= 2;
                if ((s8)fpal[a] < 0) fpal[a] = 0;
            }
            for (int a = 768 - 9; a < 768 - 3; a++) {
                fpal[a] += 2;
                if (fpal[a] > 63) fpal[a] = 63;
            }
        }
        for (int a = 0; a < 768; a++)
            demo_dac[a] = fpal[a];
        pal_pending = 1;
        if (cnt >= 33) {
            /* :336-354: vid_init(11), the scene's palette with 252..255
             * set, the window, the copper */
            for (int i = 0; i < 768; i++)
                demo_dac[i] = scene0[16 + i];
            for (int i = 0; i < 3; i++) {
                demo_dac[255 * 3 + i] = 0;
                demo_dac[252 * 3 + i] = 0;
                demo_dac[253 * 3 + i] = 63;
                demo_dac[254 * 3 + i] = 63;
            }
            visu_window(0, 319, 25, 174, 512, 9999999);
            phase = E_WAITMUS;
            cnt = 0;
        }
        return 0;
    case E_WAITMUS:                     /* :356-365, the copper runs */
        for (u32 s = 0; s < steps70; s++)
            copper2();
        if (!demo_mus_reached(19, 0))
            return 0;
        loop_start();                   /* :367-373 */
        phase = E_RUN;
#ifdef U2_FLASH
        dg_run = 1;
#endif
        loop_round();                   /* firstframe */
        return 0;
    case E_RUN:
        for (u32 s = 0; s < steps70; s++)
            copper2();
        if (!xit) {
            if (page_wait())
                return 0;
            loop_round();
            return 0;
        }
        /* :543-555: from the DAC, 16 steps of +4 from index 255 */
        for (int a = 0; a < 768; a++)
            fpal[a] = demo_dac[a];
        phase = E_FADEOUT;
#ifdef U2_FLASH
        dg_run = 0;
#endif
        cnt = 0;
        return 0;
    case E_FADEOUT:
        for (u32 s = 0; s < steps70 && cnt < 16; s++, cnt++)
            for (int a = 0; a < 768; a++) {
                fpal[a] += 4;
                if (fpal[a] > 63) fpal[a] = 63;
            }
        for (int j = 0; j < 255; j++)
            for (int i = 0; i < 3; i++)
                demo_dac[j * 3 + i] = fpal[(j + 1) * 3 + i];
        for (int i = 0; i < 3; i++)
            demo_dac[255 * 3 + i] = fpal[i];
        pal_pending = 1;
        if (cnt >= 16)
            phase = E_DONE;
        return 0;
    default:
#if defined(U2_FLASH) && !defined(PART_PROF)
        return dg_report(steps70, 1);
#else
        return 1;
#endif
    }
}
