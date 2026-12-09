/*
 * ALKU: the opening texts, then the landscape scrolling under the credits.
 * Original: reference/SecondReality/ALKU/MAIN.C (ALKU.EXE) with ASMYT.ASM
 * (outline, ascrolltext), COPPER.ASM (copper1 display start, copper2
 * palette, copper3 palette fade), TWEAK.ASM tw_opengraph; data INCLUDE.ASM
 * hzpic = HOI.IN0 + HOI.IN1, font = FONA.INC (tools/make_data.py). C++
 * version: Parts/ALKU/ALKU_MAIN.cpp ("C++:").
 *
 * The original screen (TWEAK.ASM:18-58): mode X, 400 lines, rows of 176
 * bytes (704 pixels), the display start and pel panning moved one pixel a
 * step (MAIN.C:397-412 do_scroll: start a/4 + p*88, panning a&3, p = a&1,
 * so the screen shows pixel a + 352p + X of a row). outline (ASMYT.ASM:
 * 58-104) puts the picture's 150 rows of 640 pixels twice (+0 and +352)
 * on rows 50..349, each picture row on two lines; one column of 4 pixels
 * is fetched ahead each 4 steps (MAIN.C:405-409). Seen: rows 50..349 show
 * picture pixels a..a+319, the rest colour 0. Here (320x200, the 400-line
 * parts at half height, design doc): picture row k on line 25 + k, pixels
 * a..a+319: the picture is put in both frame buffers once and moved with
 * the line table, as the original moves the display start (see "the
 * screen" below; 2026-12-06 hardware: drawing the window whole each step
 * took up to 19000 FRT counts, more than a VBlank).
 *
 * Text: colours 64..255 are the picture colour with the text level in bits
 * 6-7 (font values 1..3 -> 0x40, 0x80, 0xC0, MAIN.C:169-182; palette2,
 * fade2 :184-210 give them the text colours). The opening texts are ORed
 * on the screen at (x, y) (prt :272-291, display start 0). The credits
 * (tbuf, addtext :324-340) are XORed into both pages 16 pixels ahead
 * (fmaketext :436-469) and moved one pixel each step with the screen
 * (ascrolltext, dtau of tbuf[x] ^ tbuf[x-2]); worked out on the original's
 * memory (2026-12-06, a Python model of fmaketext / ascrolltext / the
 * display start for both pages): from the first do_scroll(1) after
 * fmaketext, tbuf x is at screen X = x + 2 on both pages. Before that the
 * text is not visible (palette entries 64..255 are copies of 0..63, :212),
 * so here the text is drawn at its screen place from the start.
 * The text at half height: a 200-line pixel takes the average of the
 * levels of its two lines, rounded half up (levels 0..3; the user's rule
 * 2026-12-05 for halving: average, then the nearest existing colour; the
 * tie is rounded up so one-line strokes stay).
 *
 * Time: the original runs on the 70 Hz retrace (COPPER.ASM: copper2
 * counts frame_count and writes cop_pal, copper3 steps the fade). Here
 * each 70 Hz step (sh/demo.c, 70/60 a VBlank) runs copper2, then the
 * part's code until it waits, then copper3, in the order of
 * MAIN/COPPER.ASM:283-325 (copper_int2) and :458-462 (copper_int0, later
 * in the frame). The part's code is MAIN.C main() as a state machine
 * (PT_* below): a wait in the original returns until the next step. The
 * original's drawing takes CPU time (counted by frame_count while the
 * scroll goes on with do_scroll(0)); here it takes none, which ends the
 * same: the waits are on frame_count and on a (MAIN.C:138, 468).
 *
 * Music waits: dis_sync() >= n (demo_sync, a threshold: reached or
 * passed). 1 after 02:00, 2 after 03:00, 3 after 03:2F, 4 after 04:2F, 4 +
 * tptr after the next ...:2F (DIS/DISINT.ASM:428-447).
 *
 * Amiga port (src/m2/parts/alku.c): an adapted version (its own text
 * positions and fade lengths); not used for values here. The C++ version
 * draws the credits at x + 1 with one page (C++:355, 401-418); the
 * original is followed.
 */
#include "demo.h"
#include "video.h"
#include "work.h"
#if defined(PART_PROF) || defined(SND_DIAG)
#include "frt.h"
#include "text.h"
#include "shared.h"
#endif

#define DATA_ALKUPIC  21        /* palette 768 (0..63) + 640 x 150 */
#define DATA_ALKUFONT 22        /* 1500 x 30, values 0..3 */
#define SCRLF         9         /* MAIN.C:7 */
#define PIC_W         640
#define PIC_H         150
#define PIC_TOP       25        /* 400-line rows 50..349 (outline at 176*50) */
#define FONT_W        1500
#define FONT_ROWS     32        /* MAIN.C loops y < 32; rows 30, 31 are 0 */
#define FONT_DATA_H   30
#define TXT_TOP       50        /* 200-line rows of the text map: 50..141 */
#define TXT_H         92        /* (tbuf rows 1..183 + 100, prt rows 120..210) */

static u8 *pic;                 /* part_work: 640 x 150 */
static u8 *ltx;                 /* part_work after it: TXT_H x 320 */
static const u8 *font;

static u8 palette[768], palette2[768], fade1[768], fade2[768];
static s16 picin[768], textin[768], textout[768];
static u8 fadepal[768], fadefrac[768];  /* COPPER.ASM:117-118 value, fraction */
static u8 dpal[768];                    /* dofade's pal (MAIN.C:304) */
static u8 dac[768];
static const u8 *cop_pal;
static const s16 *cop_fadepal;
static int do_pal, cop_dofade;
static int fonap[256], fonaw[256];

static u32 frame_count;
static int a, p, f, aa, tptr, page, fi, disp_a;
static int lc;                          /* state machine position */
static int text_on, pal_new, flip_pending, done;
static u32 txt_ver;                     /* +1 at each change of the text map */
static s16 tlo[TXT_H], thi[TXT_H];      /* text map: first, last column a row */
static int bb;                          /* the back buffer (0, 1) */
static int st_w[2];                     /* a buffer's window: picture x of X 0 */
static u32 st_v[2];                     /* its text (txt_ver) */
static s16 sp_lo[2][TXT_H], sp_hi[2][TXT_H];    /* its text: picture x */
#ifdef PART_PROF
static u16 t_ren, t_ren_max;
static u32 n_spur;          /* VBlanks showing the buffer no flip chose */
#endif

/* MAIN.C:40 (0x8F three times: the last one wins in the scan) */
static const char fonaorder[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXabcdefghijklmnopqrstuvwxyz0123456789!?,.:"
    "\x8f\x8f()+-*='\x8f\x99";

static int fcol(int y, int x)           /* font[y][x], the original's rows */
{
    return y < FONT_DATA_H ? font[y * FONT_W + x] & 3 : 0;
}

/* ---- the text map (screen place, 200 lines) ---- */

static void text_clear(void)
{
    u32 *d = (u32 *)ltx;
    for (int i = 0; i < TXT_H * 320 / 4; i++)
        d[i] = 0;
    text_on = 0;
    txt_ver++;
}

/* one level v (1..3) at screen X, 400-line row y: ORed into the field of
 * its line (bits 0-1 even line, 2-3 odd line) */
static void text_put(int x, int y, int v)
{
    int r = (y >> 1) - TXT_TOP;
    if (v == 0 || x < 0 || x >= 320 || r < 0 || r >= TXT_H)
        return;
    ltx[r * 320 + x] |= (u8)(v << ((y & 1) * 2));
}

/* the two lines' average, rounded half up, as colour bits 6-7 */
static void text_finish(void)
{
    for (int i = 0; i < TXT_H * 320; i++) {
        u32 e = ltx[i] & 3, o = (ltx[i] >> 2) & 3;
        ltx[i] = (u8)(((e + o + 1) >> 1) << 6);
    }
    for (int r = 0; r < TXT_H; r++) {
        const u8 *t = ltx + r * 320;
        int lo = 0, hi = 319;
        while (lo < 320 && !t[lo])
            lo++;
        while (hi >= lo && !t[hi])
            hi--;
        tlo[r] = (s16)lo;
        thi[r] = (s16)hi;               /* none: lo > hi */
    }
    text_on = 1;
    txt_ver++;
}

static int text_width(const char *t)    /* MAIN.C:297, 329 */
{
    int w = 0;
    while (*t)
        w += fonaw[(u8)*t++] + 2;
    return w;
}

/* prtc (MAIN.C:272-299): ORed on the screen, top-left (x - w/2, y) */
static void prtc(int x, int y, const char *t)
{
    x -= text_width(t) / 2;
    for (; *t; t++) {
        int sx = fonap[(u8)*t], w = fonaw[(u8)*t];
        for (int c = 0; c < w; c++)
            for (int r = 0; r < FONT_ROWS; r++)
                text_put(x + c, y + r, fcol(r, sx + c));
        x += w + 2;
    }
}

/* addtext / faddtext (MAIN.C:324-340, 417-434) into tbuf, and at
 * fmaketext the screen place: tbuf (x, y) at X = x + 2, 400-line row
 * y + 100 (see the top) */
static const char *pg_text[4];
static int pg_y[4], pg_n;

static void addtext(int ty, const char *t)
{
    pg_text[pg_n] = t;
    pg_y[pg_n++] = ty;
}

static void fmaketext(void)
{
    text_clear();
    for (int i = 0; i < pg_n; i++) {
        const char *t = pg_text[i];
        int x = 160 - text_width(t) / 2;
        for (; *t; t++) {
            int sx = fonap[(u8)*t], w = fonaw[(u8)*t];
            for (int c = 0; c < w; c++)
                for (int r = 0; r < FONT_ROWS; r++)
                    if (x + c <= 317)       /* fmaketext writes x - 2 < 318 */
                        text_put(x + c + 2, pg_y[i] + r + 100, fcol(r, sx + c));
            x += w + 2;
        }
    }
    text_finish();
}

/* ---- MAIN.C helpers ---- */

static void mix(const u8 *p1, const u8 *p2, int k)     /* dofade :308 */
{
    for (int b = 0; b < 768; b++)
        dpal[b] = (u8)((p1[b] * (64 - k) + p2[b] * k) >> 6);
    cop_pal = dpal;
    do_pal = 1;
}

/* do_scroll (MAIN.C:397-412) once frame_count >= SCRLF; the text needs no
 * move here (it is kept at its screen place) */
static int scroll_step(void)
{
    if (frame_count < SCRLF)
        return 0;
    frame_count -= SCRLF;
    disp_a = a;                         /* cop_start, cop_scrl */
    a++;
    p ^= 1;
    return 1;
}

static int sync_at_least(int n) { return demo_sync() >= n; }

/* ---- MAIN.C main() as a state machine ---- */
#define PT_WAIT(c) do { lc = __LINE__; __attribute__((fallthrough)); \
    case __LINE__: if (!(c)) return 0; } while (0)
#define PT_YIELD() do { lc = __LINE__; return 0; case __LINE__:; } while (0)

static int run(void)
{
    switch (lc) {
    case 0:
        for (page = 0; page < 3; page++) {
            PT_WAIT(sync_at_least(page + 1));       /* :59, 66, 72 */
            if (page == 0) {
                prtc(160, 120, "A");
                prtc(160, 160, "Future Crew");
                prtc(160, 200, "Production");
            } else if (page == 1) {
                prtc(160, 160, "First Presented");
                prtc(160, 200, "at Assembly 93");
            } else {
                prtc(160, 120, "in");
                prtc(160, 160, "\x8f");
                prtc(160, 179, "\x99");
            }
            text_finish();
            for (fi = 0; fi < 64; fi++) {           /* dofade(fade1, fade2) */
                mix(fade1, fade2, fi);
                PT_WAIT(frame_count >= 1);
                frame_count = 0;
            }
            PT_WAIT(frame_count >= 300);            /* wait(300) :245-248 */
            frame_count = 0;
            for (fi = 0; fi < 64; fi++) {           /* dofade(fade2, fade1) */
                mix(fade2, fade1, fi);
                PT_WAIT(frame_count >= 1);
                frame_count = 0;
            }
            text_clear();                           /* fonapois */
        }
        PT_WAIT(sync_at_least(4));                  /* :79 */
        for (int i = 0; i < 768; i++)               /* :81-83 */
            fadepal[i] = fade1[i];
        cop_fadepal = picin;
        cop_dofade = 128;
        a = 1; p = 1; f = 0; frame_count = 0;       /* :84-85 */
        while (cop_dofade != 0) {
            PT_WAIT(scroll_step());                 /* do_scroll(2) */
        }
        for (f = 60; a < 320; ) {                   /* :87-146 */
            if (f == 0) {
                cop_fadepal = textin;
                cop_dofade = 64;
                f += 20;
            } else if (f == 50) {
                cop_fadepal = textout;
                cop_dofade = 64;
                f++;
            } else if (f > 50 && cop_dofade == 0) {
                cop_pal = palette; do_pal = 1; f++;
                pg_n = 0;                           /* memset(tbuf, 0, ...) */
                switch (tptr++) {
                case 0:
                    addtext(50, "Graphics");
                    addtext(90, "Marvel");
                    addtext(130, "Pixel");
                    break;
                case 1:
                    addtext(50, "Music");
                    addtext(90, "Purple Motion");
                    addtext(130, "Skaven");
                    break;
                case 2:
                    addtext(30, "Code");
                    addtext(70, "Psi");
                    addtext(110, "Trug");
                    addtext(148, "Wildfire");
                    break;
                case 3:
                    addtext(50, "Additional Design");
                    addtext(90, "Abyss");
                    addtext(130, "Gore");
                    break;
                case 4:
                    break;
                default:
                    addtext(80, "BUG BUG BUG");
                    addtext(130, "Timing error");
                    break;
                }
                text_clear();                       /* ffonapois */
                scroll_step();                      /* its do_scroll(0) */
                for (;;) {                          /* :138-139 */
                    if (!(((a & 1) || !sync_at_least(4 + tptr)) && a < 319))
                        break;
                    if (!scroll_step())
                        PT_YIELD();
                }
                aa = a;
                if (aa < 320 - 12) {                /* :141 fmaketext(aa+16) */
                    fmaketext();
                    scroll_step();
                    while (a <= aa + 16)            /* :468 */
                        if (!scroll_step())
                            PT_YIELD();
                }
                f = 0;
            } else {
                f++;
            }
            PT_WAIT(scroll_step());                 /* do_scroll(1) */
        }
        if (f > 63 / SCRLF) {                       /* :147-149 */
            for (fi = 0; fi < 64; fi++) {
                mix(palette2, palette, fi);
                PT_WAIT(frame_count >= 1);
                frame_count = 0;
            }
        }
        text_clear();                               /* fonapois */
        lc = -1;
        /* fall through */
    default:
        return 1;
    }
}

/* ---- the screen: the picture in the frame buffer, moved by the line table
 * (the original's display start, MAIN.C:403) ----
 *
 * Back buffer layout while ALKU runs (bytes):
 *   0x000          line table
 *   0x200          image lines 0..24, own lines (colour 0; the measurement
 *                  overlay is drawn there, IMG_LINE)
 *   ROWB(k)        picture row k: picture x at ROWB(k) + o + x, o = the
 *                  buffer's index (a line starts at a word address, so
 *                  buffer 0 shows even windows, buffer 1 odd ones)
 *   ABLACK         one line of colour 0 (image lines 175..199, the border)
 * Each scroll step only the line table changes, and the text, which stays
 * at its screen place, is rewritten where it was or is (the columns of its
 * rows). The two buffers take the steps in turn as the original's two
 * pages (p ^= 1, MAIN.C:410). A buffer whose parity is not the window's
 * shows the window one pixel to the side until the other buffer is shown
 * (only when a call has two steps or a text change between them).
 */
#define ROW_STRIDE    648                         /* 1 + 640, rounded to 8 */
#define ROWB(k)       (IMG_BYTE + PIC_TOP * IMG_W + (u32)(k) * ROW_STRIDE)
#define ABLACK        ROWB(PIC_H)                 /* 105712, +320 < 128K */

static u16 line_word(int k, int o, int w)
{
    return (u16)((ROWB(k) + (u32)o + (u32)w) >> 1);
}

/* the back buffer (index b) set up with the picture, window b, no text */
static void layout_init(int b)
{
    volatile u16 *lt = MARS_FRAMEBUFFER;
    video_fill(0);                              /* lines 0..24 */
    for (int i = 0; i < 256; i++) {
        int y = i - IMG_TOP;
        if (y >= 0 && y < PIC_TOP)
            lt[i] = (u16)((IMG_BYTE + (u32)y * IMG_W) >> 1);
        else if (y >= PIC_TOP && y < PIC_TOP + PIC_H)
            lt[i] = line_word(y - PIC_TOP, b, b);
        else
            lt[i] = (u16)(ABLACK >> 1);
    }
    for (int k = 0; k < PIC_H; k++) {
        volatile u16 *d = (volatile u16 *)(0x24000000 + ROWB(k));
        const u8 *s = pic + k * PIC_W;
        if (b == 0) {
            for (int i = 0; i < PIC_W / 2; i++)
                d[i] = (u16)(s[2 * i] << 8 | s[2 * i + 1]);
            for (int i = PIC_W / 2; i < ROW_STRIDE / 2; i++)
                d[i] = 0;
        } else {
            d[0] = s[0];
            for (int i = 1; i < PIC_W / 2; i++)
                d[i] = (u16)(s[2 * i - 1] << 8 | s[2 * i]);
            d[PIC_W / 2] = (u16)(s[PIC_W - 1] << 8);
            for (int i = PIC_W / 2 + 1; i < ROW_STRIDE / 2; i++)
                d[i] = 0;
        }
    }
    volatile u32 *z = (volatile u32 *)(0x24000000 + ABLACK);
    for (int i = 0; i < IMG_W / 4; i++)
        z[i] = 0;
    st_w[b] = b;
    for (int r = 0; r < TXT_H; r++) {
        sp_lo[b][r] = 1;
        sp_hi[b][r] = 0;
    }
}

/* picture x .. as shown with window w: picture | text */
static u32 px(const u8 *s, const u8 *t, int x, int w)
{
    u32 v = (x >= 0 && x < PIC_W) ? s[x] : 0;
    int sx = x - w;
    if (text_on && sx >= 0 && sx < 320)
        v |= t[sx];
    return v;
}

/* the back buffer (index b) to window disp_a and the current text. 16-bit
 * writes (a byte write of 0 is lost, AGENTS.md) */
static void update(int b)
{
    int w = disp_a;
    if ((w & 1) != b)
        w = w > 0 ? w - 1 : w + 1;
    volatile u16 *lt = MARS_FRAMEBUFFER;
    for (int k = 0; k < PIC_H; k++)
        lt[IMG_TOP + PIC_TOP + k] = line_word(k, b, w);
    for (int r = 0; r < TXT_H; r++) {
        int nlo = 1, nhi = 0;
        if (text_on && tlo[r] <= thi[r]) {
            nlo = w + tlo[r];
            nhi = w + thi[r];
        }
        int lo = nlo, hi = nhi;
        if (sp_lo[b][r] <= sp_hi[b][r]) {   /* and where the text was */
            if (lo > hi) {
                lo = sp_lo[b][r];
                hi = sp_hi[b][r];
            } else {
                if (sp_lo[b][r] < lo) lo = sp_lo[b][r];
                if (sp_hi[b][r] > hi) hi = sp_hi[b][r];
            }
        }
        sp_lo[b][r] = (s16)nlo;
        sp_hi[b][r] = (s16)nhi;
        if (lo > hi)
            continue;
        int k = r + TXT_TOP - PIC_TOP;
        u32 base = ROWB(k) + (u32)b;            /* byte of picture x 0 */
        u32 a0 = (base + (u32)lo) & ~1u, a1 = base + (u32)hi;
        const u8 *s = pic + k * PIC_W, *t = ltx + r * 320;
        volatile u16 *d = (volatile u16 *)(0x24000000 + a0);
        for (u32 ad = a0; ad <= a1; ad += 2) {
            int x = (int)(ad - base);
            *d++ = (u16)(px(s, t, x, w) << 8 | px(s, t, x + 1, w));
        }
    }
    st_w[b] = w;
    st_v[b] = txt_ver;
}

/* at the end: the window at disp_a into the back buffer in the usual
 * layout (lines 25..174), for the parts after ALKU */
static void render(void)
{
    u32 sh = (u32)(disp_a & 3) * 8;
    for (int k = 0; k < PIC_H; k++) {
        const u32 *s = (const u32 *)(pic + k * PIC_W + (disp_a & ~3));
        volatile u32 *d = (volatile u32 *)IMG_LINE(PIC_TOP + k);
        int tr = PIC_TOP + k - TXT_TOP;
        const u32 *t = (text_on && tr >= 0 && tr < TXT_H)
            ? (const u32 *)(ltx + tr * 320) : 0;
        if (sh == 0) {
            if (t) for (int i = 0; i < 80; i++) d[i] = s[i] | t[i];
            else   for (int i = 0; i < 80; i++) d[i] = s[i];
        } else {
            u32 w0 = s[0];
            for (int i = 0; i < 80; i++) {
                u32 w1 = s[i + 1];
                u32 v = w0 << sh | w1 >> (32 - sh);
                d[i] = t ? v | t[i] : v;
                w0 = w1;
            }
        }
    }
}

void alku_init(void)
{
    const u8 *d = demo_data(DATA_ALKUPIC, 0);
    font = demo_data(DATA_ALKUFONT, 0);
    pic = (u8 *)part_work;
    ltx = pic + PIC_W * PIC_H;
    {
        const u32 *s = (const u32 *)(d + 768);
        u32 *o = (u32 *)pic;
        for (int i = 0; i < PIC_W * PIC_H / 4; i++)
            o[i] = s[i];
    }

    /* init() MAIN.C:154-243 */
    for (int i = 0; i < 768; i++) {
        palette[i] = d[i];                  /* :161 hzpic+16 */
        fade1[i] = fade2[i] = palette2[i] = 0;
        fadefrac[i] = 0;                    /* COPPER.ASM:117 dup(?) */
    }
    for (int y = 0; y < 768; y += 3) {      /* :184-210 */
        for (int c = 0; c < 3; c++) {
            if (y < 64 * 3) {
                palette2[y + c] = palette[y + c];
            } else {
                int k = y < 128 * 3 ? 1 : y < 192 * 3 ? 2 : 3;
                fade2[y + c] = palette[k * 3 + c];
                palette2[y + c] = (u8)((fade2[y + c] * 63 +
                    palette[y % (64 * 3) + c] * (63 - palette[k * 3 + c])) >> 6);
            }
        }
    }
    for (int i = 192; i < 768; i++)         /* :212 */
        palette[i] = palette[i - 192];
    for (int i = 0; i < 256; i++)
        fonap[i] = fonaw[i] = 0;
    {                                       /* :214-235 */
        int x = 0;
        for (const char *o = fonaorder; x < FONT_W && *o; o++) {
            int y;
            while (x < FONT_W) {
                for (y = 0; y < FONT_ROWS; y++) if (fcol(y, x)) break;
                if (y != FONT_ROWS) break;
                x++;
            }
            int b = x;
            while (x < FONT_W) {
                for (y = 0; y < FONT_ROWS; y++) if (fcol(y, x)) break;
                if (y == FONT_ROWS) break;
                x++;
            }
            fonap[(u8)*o] = b;
            fonaw[(u8)*o] = x - b;
        }
        fonap[32] = FONT_W - 20;
        fonaw[32] = 16;
    }
    for (int i = 0; i < 768; i++) {         /* :237-242 */
        textin[i] = (s16)((palette2[i] - palette[i]) * 256 / 64);
        textout[i] = (s16)((palette[i] - palette2[i]) * 256 / 64);
        picin[i] = (s16)((palette[i] - fade1[i]) * 256 / 128);
    }

    /* tw_opengraph (cleared, overscan colour 0), DAC = fade1 (black) */
    for (int i = 0; i < 768; i++)
        demo_dac[i] = dac[i] = fade1[i];
    demo_dac_upload();
    for (int k = 0; k < 2; k++) {
        layout_init(k);
        video_flip();
    }
    bb = 0;
    text_clear();
    a = p = f = aa = tptr = 0;
    disp_a = 0;
    frame_count = 0;
    cop_pal = 0;
    cop_fadepal = 0;
    do_pal = cop_dofade = 0;
    lc = 0;
    for (int k = 0; k < 2; k++)
        st_v[k] = txt_ver;
    pal_new = flip_pending = done = 0;
#ifdef PART_PROF
    t_ren_max = 0;
    n_spur = 0;
#endif
}

int alku_frame(u32 steps70)
{
    if (flip_pending) {
        video_flip_wait();
        flip_pending = 0;
        bb ^= 1;
    }
#ifdef PART_PROF
    if (!flip_pending && video_fs_mismatch())
        n_spur++;
#endif
    if (steps70 > 8)                        /* catch-up cap (AGENTS.md) */
        steps70 = 8;
    for (u32 s = 0; s < steps70 && !done; s++) {
        frame_count++;                      /* copper2 */
        if (do_pal) {
            for (int i = 0; i < 768; i++)
                dac[i] = cop_pal[i];
            do_pal = 0;
            pal_new = 1;
        }
        done = run();
        if (cop_dofade) {                   /* copper3 COPPER.ASM:121-148 */
            cop_dofade--;
            cop_pal = fadepal;
            do_pal = 1;
            for (int i = 0; i < 768; i++) {
                u32 v = ((u32)fadepal[i] << 8 | fadefrac[i]) + (u16)cop_fadepal[i];
                fadepal[i] = (u8)(v >> 8);
                fadefrac[i] = (u8)v;
            }
        }
    }
    if (pal_new) {
        for (int i = 0; i < 768; i++)
            demo_dac[i] = dac[i] & 63;
        demo_dac_upload();
        pal_new = 0;
#ifdef PART_PROF
        static const u16 tp[2] = { COLOR(31, 0, 0), COLOR(0, 0, 8) };
        video_set_palette(tp, 1, 2);    /* overlay readable (measurement) */
#endif
    }
    if (!done && (st_w[bb ^ 1] != disp_a || st_v[bb ^ 1] != txt_ver)) {
#ifdef PART_PROF
        u16 t0 = frt_read();
#endif
        update(bb);
#ifdef PART_PROF
        t_ren = (u16)(frt_read() - t0);
        if (t_ren > t_ren_max)
            t_ren_max = t_ren;
        char buf[40], *q = buf;
        /* one line: only image lines 0..24 are free in this layout */
        q = text_str(q, "R"); q = text_udec(q, t_ren, 1);
        q = text_str(q, " X"); q = text_udec(q, t_ren_max, 1);
        /* (S, the VBlanks showing a buffer no flip chose, was 0 on
         * hardware 2026-12-06 and makes room here) the mixer: F buffers
         * the interrupt mixed (as RAYSCRL's line 5), U tick records
         * missing, M the longest buffer's mixing */
        q = text_str(q, " F"); q = text_udec(q, SHARED->s_mix_late, 1);
        q = text_str(q, " U"); q = text_udec(q, SHARED->s_underruns, 1);
        q = text_str(q, " M"); q = text_udec(q, SHARED->s_mix_max, 1);
        text_draw(4, 2, buf);
#elif defined(SND_DIAG)
        {
            char buf[40];
            demo_snd_line(buf);
            text_draw(4, 2, buf);
        }
#endif
        video_flip_request();
        flip_pending = 1;
    }
    if (done) {
        if (flip_pending) {
            video_flip_wait();
            flip_pending = 0;
        }
#ifndef ALKU_END_319
        /* user choice (2026-12-09, "no shift", the default; -DALKU_END_319
         * for the original's place): the last picture at
         * x = 320, where U2ABG.UH matches ALKU's picture (measured 100%,
         * 319: 85%); the original's last window is 319 (MAIN.C:87, a < 320) */
        disp_a = 320;
#endif
        for (int k = 0; k < 2; k++) {       /* the usual layout again */
            video_fill(0);
            video_set_border(0);
            video_std_lines();
            render();
            video_flip();
        }
    }
    return done;
}
