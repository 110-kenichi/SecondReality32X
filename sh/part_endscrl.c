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
 *   half across and half down, by a 2x2 box filter (the average of the
 *   four pixels' greys, 13 levels; user instruction 2026-12-05: shrink with
 *   a filter, not by dropping lines). The pairs of rows start at each text
 *   line's row 0: (0,1) .. (12,13) .., so every text line looks the same.
 *   History: A first took every other scan line; on hardware the letters'
 *   bottom row (font row 13, the most ink; rows 0..13 are the letters) was
 *   lost or grey for half the text lines, because 25 rows per text line is
 *   odd. Pairs that run across text lines would still halve row 13 for
 *   half the lines (measured: bottom shown row 9420 against 15830).
 *   Lines per screen, letter shape and speed are as in A.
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
#include "text.h"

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
    int height = textline[0] == '[' ?
                 (textline[1] - '0') * 10 + (textline[2] - '0') : FONAY;
    /* filtered 2:1 (see above): rows (0,1), (2,3), .. of the text line are
     * summed into sum[] (first row x2 when it is alone) */
    u8 *dst = (line & 1) ? scan2 : scan;
    for (int i = 0; i < SRC_W; i++)
        dst[i] = 0;
    for (a = 0, x = tstart; a < chars; a++, x += 2)
        for (b = 0; b < fonaw[textline[a]]; b++, x++)
            if (x >= 0 && x < SRC_W)
                dst[x] = font[line * FONT_W + fonap[textline[a]] + b];
    int emit = 0;
    if (line & 1) {                          /* second row of a pair */
        for (int i = 0; i < SRC_W; i++)
            scan[i] += scan2[i];
        emit = 1;
    } else if (line + 1 == height) {         /* odd height: last row alone */
        /* shown once every second time, so that on average two scan lines
         * make one shown line (the font's row 24 and the "[NN" rows are
         * empty, so nothing is lost) */
        if (shown * 2 < src_lines + 1) {
            for (int i = 0; i < SRC_W; i++)
                scan[i] = (u8)(scan[i] * 2);
            emit = 1;
        }
    }
    if (emit) {
        /* 2x2 sum 0..12 = colour number (grey 5 x sum, set_palette) */
        u32 *h = hist[shown % HIST];
        for (int i = 0; i < IMG_W / 4; i++) {
            const u8 *s = &scan[i * 8];
            h[i] = (u32)(s[0] + s[1]) << 24 | (u32)(s[2] + s[3]) << 16 |
                   (u32)(s[4] + s[5]) << 8 | (u32)(s[6] + s[7]);
        }
        shown++;
    }
    src_lines++;
    line = line + 1 - hw_div(line + 1, height) * height;   /* C++:82-90: (line + 1) % height */
    if (textline[0] == '%')
        tptr = text;
}

static void set_palette(void)
{
    /* MAIN.C:27-29: value v = grey 20 v (1..3 = 20, 40, 60); colour 0
     * black (mode 0Eh set, MAIN.C:22-23). A 2x2 block of values summing to
     * s has the average grey 20 s / 4 = 5 s: colour number s = 0..12. */
    for (int c = 0; c <= 12; c++)
        for (int k = 0; k < 3; k++)
            demo_dac[c * 3 + k] = (u8)(5 * c);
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
#ifdef SND_DIAG
    /* the sound diagnosis line in lines IMG_H.. (after the ring), shown in
     * display rows 0..TEXT_CH-1 (over the top 6 image rows) */
    char buf[40];
    demo_snd_line(buf);
    text_colors(12, 0);
    text_draw(4, IMG_H, buf);
    for (u32 i = 0; i < TEXT_CH; i++)
        MARS_FRAMEBUFFER[i] = (u16)((IMG_BYTE + (IMG_H + i) * IMG_W) >> 1);
#endif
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
