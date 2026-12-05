/*
 * ENDSCRL: the closing text scroller.
 * Original: reference/SecondReality/ENDSCRL/MAIN.C (ENDSCRL.EXE, MAIN/U2.ASM
 * :913-916). The reference sources are a little older than the release:
 * the release font is 25 rows high, 1550 wide, and the text has "[NN" lines
 * (blank space NN rows high) and a "%" line (back to the start). Those come
 * from the C++ version, Parts/ENDSCRL/ENDSCRL_MAIN.cpp (cited "C++:" below),
 * which matches the release.
 *
 * The original screen is 640x400, 16 colours, colours 1..3 grey 20/40/60
 * (MAIN.C:21-41; the font uses values 0..3 only). The 32X shows 320 pixels
 * across, so (user decision 2026-12-05: "ENDSCRL の画面の作り方は A で"):
 *   - across: two original pixels a, b become one, colour a*4+b, whose
 *     palette entry is the average of the two greys;
 *   - down: two original scan lines become one, the brighter value of the
 *     two for each pixel.
 *     Changed 2026-12-05 after the hardware check ("文字の一番下の行が消えている
 *     もしくはグレーになりすぎている"): A took every other scan line. The
 *     font's letters are rows 0..13 (row 13 the bottom, the most ink); 25
 *     rows per text line is odd, so every other line dropped row 13 for half
 *     the text lines and showed row 12 (many value-1 pixels) as the bottom.
 *     Lines per screen, letter shape and speed are as in A.
 *
 * Timing: the main loop is `if (dis_waitb()==1) dis_waitb(); do_scroll();`
 * (MAIN.C:45-49, C++:160-164): one original scan line per two 70 Hz frames
 * (35 per second). Here one shown line per two scan lines: 17.5 per second.
 *
 * do_scroll (C++:45-98): when a text row starts (line == 0) take the next
 * text line up to '\n', centre it ((639 - width)/2, each char adds its
 * width + 2); draw font row `line` of every char into a cleared 640 line
 * (C++ copies the font value; MAIN.C ORs bit planes of a cleared line, the
 * same where letters do not overlap); the new line is the bottom line of the
 * screen (start address = written line + 1). "[NN" lines draw nothing and
 * last NN rows; "%" goes back to the text start after its rows.
 *
 * Screen: the 200 image lines of each frame buffer are a ring; the 32X line
 * table puts the newest line at the bottom (no copying). Lines are kept in a
 * small history so the other buffer gets them after the flip.
 */
#include "demo.h"
#include "video.h"

#define DATA_ENDFONT  3
#define DATA_ENDTEXT  4
#define FONAY         25        /* C++:7 */
#define FONT_W        1550      /* C++:107 */
#define SRC_W         640
#define HIST          8         /* shown lines kept for the other buffer */

/* C++:11-15 (the release's order; MAIN.C:13 is older) */
static const char fonaorder[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXabcdefghijklmnopqrstuvwxyz0123456789!?,.:"
    "\x8F\x8F" "()+-*='Z" "\x84\x94" "Y/&";

static const u8 *font, *text, *tptr;
static int fonap[256], fonaw[256];
static u8 textline[100];
static int tstart, chars, line;
static u32 src_lines;           /* original scan lines done (yscrl, not wrapped) */
static u32 shown;               /* lines made for the screen */
static u32 done[2];             /* lines written into each frame buffer */
static int back;                /* which of the two is the back buffer now */
static int flip_pending;
static u32 half;                /* 70 Hz frames not used yet (two per do_scroll) */
static u8 scan[SRC_W], scan2[SRC_W];
static u32 hist[HIST][IMG_W / 4];

static void init_font(void)     /* MAIN.C:103-124, C++:107-133 */
{
    int x = 0, y, b;
    const char *o = fonaorder;
    for (int i = 0; i < 256; i++)
        fonap[i] = fonaw[i] = 0;
    while (x < FONT_W && *o) {
        while (x < FONT_W) {
            for (y = 0; y < FONAY; y++)
                if (font[y * FONT_W + x]) break;
            if (y != FONAY) break;
            x++;
        }
        b = x;
        while (x < FONT_W) {
            for (y = 0; y < FONAY; y++)
                if (font[y * FONT_W + x]) break;
            if (y == FONAY) break;
            x++;
        }
        fonap[(u8)*o] = b;
        fonaw[(u8)*o] = x - b;
        o++;
    }
    fonap[32] = FONT_W - 20;
    fonaw[32] = 16;
}

static void do_scroll(void)     /* C++:45-98 */
{
    int a, b, x;
    if (line == 0) {
        for (a = 0, tstart = 0, chars = 0; *tptr != '\n'; a++, chars++) {
            textline[a] = *tptr;
            tstart += fonaw[*tptr++] + 2;
        }
        textline[a] = *tptr++;
        tstart = (639 - tstart) / 2;
        if (textline[0] == '[')
            chars = 0;
    }
    /* two scan lines make one shown line, the brighter value of the two
     * (see above): the first is drawn into scan, the second into scan2 */
    u8 *dst = (src_lines & 1) ? scan2 : scan;
    for (int i = 0; i < SRC_W; i++)
        dst[i] = 0;
    for (a = 0, x = tstart; a < chars; a++, x += 2)
        for (b = 0; b < fonaw[textline[a]]; b++, x++)
            if (x >= 0 && x < SRC_W)
                dst[x] = font[line * FONT_W + fonap[textline[a]] + b];
    if (src_lines & 1) {
        for (int i = 0; i < SRC_W; i++)
            if (scan2[i] > scan[i])
                scan[i] = scan2[i];
        u32 *h = hist[shown % HIST];
        for (int i = 0; i < IMG_W / 4; i++) {
            const u8 *s = &scan[i * 8];
            h[i] = (u32)(s[0] * 4 + s[1]) << 24 | (u32)(s[2] * 4 + s[3]) << 16 |
                   (u32)(s[4] * 4 + s[5]) << 8 | (u32)(s[6] * 4 + s[7]);
        }
        shown++;
    }
    src_lines++;
    if (textline[0] == '[') {
        int height = (textline[1] - '0') * 10 + (textline[2] - '0');
        line = (line + 1) % height;
    } else {
        line = (line + 1) % FONAY;
    }
    if (textline[0] == '%')
        tptr = text;
}

static void set_palette(void)
{
    /* MAIN.C:27-29: 1..3 = grey 20, 40, 60; colour 0 black (mode 0Eh set,
     * MAIN.C:22-23). Two pixels a, b -> colour a*4+b, the average grey. */
    static const u8 lev[4] = { 0, 20, 40, 60 };
    for (int a = 0; a < 4; a++)
        for (int b = 0; b < 4; b++)
            for (int k = 0; k < 3; k++)
                demo_dac[(a * 4 + b) * 3 + k] = (u8)((lev[a] + lev[b]) / 2);
    demo_dac_upload();
}

static void update_back(void)
{
    while (done[back] < shown) {
        u32 slot = done[back] % IMG_H;
        volatile u32 *d = (volatile u32 *)IMG_LINE(slot);
        const u32 *s = hist[done[back] % HIST];
        for (int i = 0; i < IMG_W / 4; i++)
            d[i] = s[i];
        done[back]++;
    }
    /* newest line at the bottom (C++:92 setstart(yscrl) after yscrl++) */
    u32 top = done[back] % IMG_H;
    for (u32 i = 0; i < IMG_H; i++)
        MARS_FRAMEBUFFER[IMG_TOP + i] = (u16)((IMG_BYTE + ((top + i) % IMG_H) * IMG_W) >> 1);
}

void endscrl_init(void)
{
    font = demo_data(DATA_ENDFONT, 0);
    text = demo_data(DATA_ENDTEXT, 0);
    tptr = text;
    init_font();
    line = 0;
    src_lines = shown = 0;
    done[0] = done[1] = 0;
    back = 0;
    half = 0;
    for (int k = 0; k < 2; k++) {       /* C++:138 clearScreen; border colour 0 */
        video_fill(0);
        video_set_border(0);
        update_back();                  /* line table of this buffer */
        video_flip();
        back ^= 1;
    }
    flip_pending = 0;
    set_palette();
}

int endscrl_frame(u32 steps70)
{
    if (flip_pending) {
        video_flip_wait();
        back ^= 1;
        flip_pending = 0;
    }
    /* two 70 Hz frames per do_scroll (MAIN.C:47); when more passed, the
     * original still does one do_scroll per loop: at most one here */
    half += steps70;
    if (half >= 2) {
        half -= 2;
        do_scroll();
    }
    if (half > 1)
        half = 1;
    if (done[back] != shown) {
        update_back();
        video_flip_request();           /* swap at the next VBlank */
        flip_pending = 1;
    }
    return 0;                           /* runs until the demo ends */
}
