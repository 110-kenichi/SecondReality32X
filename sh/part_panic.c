/*
 * PANIC (PANICEND.EXE): the troll picture switched off like a TV.
 * Original: reference/SecondReality/PANIC/SHUTDOWN.C:57-137 (loader
 * build: the screen and palette TECHNO left). C++ version:
 * Parts/PANIC/SHUTDOWN.cpp:55-140 (the same steps).
 *
 * ---- The original ----
 *
 * VRAM: 160-byte rows (640 pixels), TROLL.UP (400 lines) in the right
 * half, the left half colour 0. Each waitb starts one 70 Hz frame F; the
 * CRTC start is latched at the waitb, the palette and VRAM are written
 * right after it (so for the whole frame):
 *   F 0      :61-82   row 0 cleared, left half rows 150..249 = a 1/4
 *            copy (row 150 + y = line y * 4); start 100 * 160 (set
 *            before waitb #1); after it double scan (CRTC 9 = 41h),
 *            fadepals[3], colour 0 = (63, 63, 63): display row r (0..199)
 *            = row 100 + r: the picture at half height in r 50..149
 *            (line (r - 50) * 4) on white.
 *   F 1, 2   :83-90   start 0 (set before waitb #2), fadepals[20] (colour
 *            0 black again), row offset 320 bytes (CRTC 13h = A0h):
 *            display row r = row 2 r: r 75..124 = line (r - 75) * 8.
 *   F 3..13  :91-102  a = 32, 26, 21, 17, 14, 11, 9, 7, 5, 4, 3 (a * 5 / 6):
 *            fadepals[63 - a]; rows 100 - a/2 + b (b 0..a-1) = line
 *            400 b / a; rows 100 +- (a/2..a) colour 0 (what is outside
 *            them is black already). After a = 3 (F 13) :104-105 clear
 *            rows 99 and 101 at once: F 13 shows row 100 (line 133) only.
 *   F 14..60 :116-127 x = 20, 23, .., 158: row 100 pixels x..x+3 and
 *            317-x..320-x to colour 0 (x 0..19 and 301..319 stay).
 *   F 60     :129     after the last one, pixel (160, 100) = colour 1.
 *   F 61..120 :130-135 colour 1 = (int)(cos(a / 120 * 6 pi) * 31 + 32),
 *            a = F - 61.
 *   F 121..190 :136   sleep(1): 70 frames, the screen as it is.
 *   fadepals[a][b] = (a * 63 + kuvapal[b] * (64 - a)) / 64 for b >= 3;
 *   b 0..2 (colour 0) stay 0 (:62).
 * Then U2.ASM:830-849 (after exe7): wait while dis_musplus() >= 0, then
 * while it is <= 0.
 *
 * Here as the C++ version (user decision 2026-12-07 "C++版に合わせて",
 * after the original's wait did not go on to MNTSCRL on hardware): no
 * sleep(1) (Parts/PANIC/SHUTDOWN.cpp ends after the dot, :128-141), and
 * main.cpp:205-217 waits while getPlusFlags() >= 0, then while it is
 * < 0: it goes on at >= 0 (the original at > 0).
 *
 * ---- Here ----
 *
 * The 200 display rows are the original's double-scanned rows, one to
 * one. The picture (TROLL.UP, 400 lines -> 200 as the other 400-line
 * pictures, tools/make_data.py, the data TECHNO uses) is drawn once into
 * both buffers; each frame only the line table points each row at a
 * picture row (line L: row L >> 1) or at the black line (colour 0, also
 * the border: overscan colour 0, inittwk), and row 100 from F 13 on at a
 * spare line holding line 133 with the cleared pixels and the dot. Colour
 * 0 is white in F 0, so the black rows and the border are white there,
 * as the original's left half and overscan.
 *
 * Time: one waitb a step (sh/demo.c 7 / 6 a VBlank). The frame shown is
 * the last one the steps reached. Started as the first part (START_PART
 * 7) the picture's palette is TECHNO's last (setpalarea of TROLL.UP's
 * 512 bytes, KOE.C:704-705; the rest 0, as TECHNO leaves it).
 */
#include "demo.h"
#include "video.h"

#define DATA_TROLL    48        /* palette 768 (0..63) + 320x200 */
#define SPARE_BYTE    (BLACK_BYTE + IMG_W)     /* row 100 from F 13 */

#define F_LINE   13
#define F_ERASE  14
#define F_DOT    60
#define F_PULSE  61
#define F_END    121            /* C++: no sleep(1) (original 191) */

static const u8 squash_a[11] = { 32, 26, 21, 17, 14, 11, 9, 7, 5, 4, 3 };

/* :133 (int)(cos(a / 120.0 * 3 * 2 * 3.1415926535) * 31.0 + 32), a 0..59
 * (the same expression evaluated in Python, truncated as the int cast) */
static const u8 dot_pulse[60] = {
    63, 62, 61, 59, 57, 53, 50, 46, 41, 36, 32, 27,
    22, 17, 13, 10,  6,  4,  2,  1,  1,  1,  2,  4,
     6, 10, 13, 17, 22, 27, 31, 36, 41, 46, 50, 53,
    57, 59, 61, 62, 63, 62, 61, 59, 57, 53, 50, 46,
    41, 36, 32, 27, 22, 17, 13, 10,  6,  4,  2,  1,
};

static const u8 *pix;           /* 320x200 */
static u8 kuvapal[768];
static int frame70;             /* F */
static int drawn[2];            /* F each buffer shows (-1 none) */
static int bb;                  /* back buffer */
static int flip_pending, pal_pending;
static int gate;                /* U2.ASM: 0 wait musplus < 0, 1 wait > 0 */
static u32 spare[IMG_W / 4];

/* original line (0..399) on display row r in frame f; -1 colour 0;
 * -2 the spare line */
static int src_line(int f, int r)
{
    if (f == 0)
        return r >= 50 && r < 150 ? (r - 50) * 4 : -1;
    if (f <= 2)
        return r >= 75 && r < 125 ? (r - 75) * 8 : -1;
    if (f < F_LINE) {
        int a = squash_a[f - 3], b = r - 100 + a / 2;
        return b >= 0 && b < a ? hw_div(400 * b, a) : -1;
    }
    return r == 100 ? -2 : -1;
}

static void build(int f)
{
    volatile u16 *lt = MARS_FRAMEBUFFER;
    for (int i = 0; i < 256; i++) {
        int r = i - IMG_TOP, l = r >= 0 && r < IMG_H ? src_line(f, r) : -1;
        u32 byte = l == -2 ? SPARE_BYTE :
                   l < 0 ? BLACK_BYTE : IMG_BYTE + (u32)(l >> 1) * IMG_W;
        lt[i] = (u16)(byte >> 1);
    }
    if (f >= F_LINE) {          /* row 100: line 133 (a = 3, b = 1) */
        u8 *s = (u8 *)spare;
        const u8 *p = pix + (400 * 1 / 3 >> 1) * IMG_W;
        for (int x = 0; x < IMG_W; x++)
            s[x] = p[x];
        if (f >= F_ERASE) {     /* x = 20 .. xl done */
            int xl = 20 + 3 * ((f > F_DOT ? F_DOT : f) - F_ERASE);
            for (int x = 20; x <= xl + 3; x++)
                s[x] = 0;
            for (int x = 317 - xl; x <= 300; x++)
                s[x] = 0;
        }
        if (f >= F_DOT)
            s[160] = 1;
        volatile u32 *d = (volatile u32 *)((volatile u8 *)0x24000000 + SPARE_BYTE);
        for (int i = 0; i < IMG_W / 4; i++)     /* longs: 0 bytes kept */
            d[i] = spare[i];
    }
}

static void palette(int f)
{
    int a = f == 0 ? 3 : f <= 2 ? 20 : f < F_LINE ? 63 - squash_a[f - 3] : 60;
    for (int b = 0; b < 3; b++)
        demo_dac[b] = f == 0 ? 63 : 0;          /* :81, :62 */
    for (int b = 3; b < 768; b++)
        demo_dac[b] = (u8)((a * 63 + kuvapal[b] * (64 - a)) / 64);
    if (f >= F_PULSE) {
        int k = f - F_PULSE;
        u8 v = dot_pulse[k > 59 ? 59 : k];
        demo_dac[3] = demo_dac[4] = demo_dac[5] = v;
    }
}

void panic_init(void)
{
    const u8 *d = demo_data(DATA_TROLL, 0);
    pix = d + 768;
    if (demo_first) {           /* TECHNO's last palette (see the top) */
        for (int i = 0; i < 768; i++)
            demo_dac[i] = i < 512 ? d[i] : 0;
    }
    for (int i = 0; i < 768; i++)   /* :52 getpal */
        kuvapal[i] = demo_dac[i];
    frame70 = 0;
    for (int k = 0; k < 2; k++) {
        demo_draw_picture(pix);
        video_set_border(0);
        build(0);
        video_flip();
        MARS_VDP_SHIFT = 0;     /* TECHNO's TROLL may leave 1 */
        if (k == 0) {
            palette(0);
            demo_dac_upload();
        }
    }
    drawn[0] = drawn[1] = 0;
    bb = 0;
    flip_pending = pal_pending = 0;
    gate = 0;
}

int panic_frame(u32 steps70)
{
    if (flip_pending) {         /* the last call's frame: shown now */
        video_flip_wait();
        flip_pending = 0;
        bb ^= 1;
    }
    if (pal_pending) {
        demo_dac_upload();
        pal_pending = 0;
    }
    if (frame70 < F_END) {
        frame70 += (int)steps70;
        if (frame70 > F_END)
            frame70 = F_END;
        int f = frame70 < F_END ? frame70 : F_END - 1;
        if (drawn[bb] != f) {
            build(f);
            drawn[bb] = f;
            video_flip_request();
            flip_pending = 1;
            palette(f);
            pal_pending = 1;
        }
        return 0;
    }
    /* C++ main.cpp:205-217. musplus >= 0 is a window (order 42 rows
     * 0..31 after the 0xFE at 41): when PANIC ends after it, the wait
     * would run on to the next 0xFE (46). So, as the A1200 port
     * (src/m2/main.c:1696-1702, reached or passed, AGENTS.md): also on
     * once the music is at or past 42:00, where that window starts. */
    int a = demo_musplus(), go;
    if (gate == 0 && a < 0)
        gate = 1;
    go = demo_mus_reached(42, 0) || (gate == 1 && a >= 0);
    if (!go)
        return 0;
    /* the line tables point at the black line and the spare line: the
     * next part (MNTSCRL) draws with the usual layout and does not set
     * it, so its picture stayed black (2026-12-07 hardware). Both
     * buffers: black image, border 0, the usual line table (as ALKU's
     * end, sh/part_alku.c:672-678). */
    for (int k = 0; k < 2; k++) {
        video_fill(0);
        video_set_border(0);
        video_std_lines();
        video_flip();
    }
    return 1;
}
