/*
 * ENDLOGO: the end picture flashes in from white, waits for the music,
 * fades to black.
 * Original: reference/SecondReality/END/END.C (run as ENDLOGO.EXE,
 * MAIN/U2.ASM:101, :910-911), picture END/PIC.UH (320x400, colours up to
 * 71), shown at 320x200 (tools/make_data.py, every other line).
 * C++ version: SecondRealityPlusPlus Parts/END/END.cpp (same steps).
 *
 * END.C, step by step (one "waitb" = one dis_waitb(), 70 Hz):
 *   :53-59  overscan (border) = colour 255
 *   :61     waitb 1
 *   :62-63  colours 0..254 = 63,63,63 (colour 255 kept)
 *   :81-87  overscan = colour 0
 *   :89     waitb 2, :90-91 colours 0..254 = 63 again
 *   :92     waitb 3..34
 *   :94-99  draw the picture (palette white: not visible)
 *   :101-106 for c = 0..128: pal2 = ((128-c)*63 + palette*c)/128,
 *           waitb, setpalarea(pal2,0,255)                   (129 waitb)
 *   :107-111 up to 5000 x { waitb; if (dis_musplus() > -16) break; }
 *   :112-117 for c = 63..0: pal2 = palette*c/64, waitb,
 *           setpalarea(pal2,0,255)                          (64 waitb)
 * The screen before the picture: the original keeps the previous part's
 * memory (all white then); the C++ version clears it (END.cpp:20), done
 * here with colour 0.
 *
 * setpalarea (END/ASM.ASM:94-115) writes count*2 + first = 510 bytes
 * (colours 0..169); the C++ version writes count*3. The picture uses
 * colours 0..71 only, so both look the same; kept as the original.
 *
 * The music wait is "reached or passed" (AGENTS.md, demo_musplus_reached).
 * Drawing time is not counted (CPU bound in the original): the first call
 * after drawing is the first waitb of the fade, as in part_beglogo.c.
 */
#include "demo.h"
#include "video.h"

#define DATA_ENDPIC   2      /* tools/make_data.py: palette (768, 0..63) + 320x200 */
#define SETPAL_BYTES  (255 * 2 + 0)     /* setpalarea(...,0,255), see above */
#define WHITE_WAITB   34     /* :61, :89, :92 (1 + 1 + 32) */
#define MUS_WAIT_MAX  5000   /* :107 */
#define MUS_PLUS_LO   (-16)  /* :110 dis_musplus() > -16 */

static const u8 *pic_pal, *pic_pixels;
static int phase;            /* 0 white, 1 fade in, 2 music wait, 3 fade out */
static u32 n;                /* waitb counted in the phase */
static int armed;

static void set_white(void)
{
    for (int i = 0; i < 255 * 3; i++)   /* :62-63, colour 255 kept */
        demo_dac[i] = 63;
}

void endlogo_init(void)
{
    const u8 *d = demo_data(DATA_ENDPIC, 0);
    pic_pal = d;
    pic_pixels = d + 768;
    for (int k = 0; k < 2; k++) {       /* both buffers: colour 0 (END.cpp:20), border 255 */
        video_fill(0);
        video_set_border(255);
        video_flip();
    }
    phase = 0;
    n = 0;
    armed = 0;
}

int endlogo_frame(u32 steps70)
{
    int op = 0, c = 0;       /* last palette change: 1 white, 2 fade in, 3 fade out */
    for (u32 s = 0; s < steps70; s++) {          /* one dis_waitb() each */
        if (phase == 0) {
            if (++n == 1) {
                set_white();
                for (int k = 0; k < 2; k++) {    /* :81-87 overscan = colour 0 */
                    video_set_border(0);
                    video_flip();
                }
                op = 1;
            }
            if (n < WHITE_WAITB)
                continue;
            for (int k = 0; k < 2; k++) {        /* :94-99 */
                demo_draw_picture(pic_pixels);
                video_flip();
            }
            phase = 1;
            n = 0;
            break;                               /* drawing time not counted */
        }
        if (phase == 1) {
            c = (int)n++;                        /* c = 0..128 */
            op = 2;
            if (c == 128) {
                phase = 2;
                n = 0;
            }
            continue;
        }
        if (phase == 2) {
            n++;
            if (demo_musplus_reached(&armed, MUS_PLUS_LO) || n >= MUS_WAIT_MAX) {
                phase = 3;
                n = 0;
            }
            continue;
        }
        /* phase 3 */
        c = 63 - (int)n++;                       /* c = 63..0 */
        op = 3;
        if (c == 0)
            break;
    }
    if (op == 2) {
        for (int i = 0; i < SETPAL_BYTES; i++)
            demo_dac[i] = (u8)(((128 - c) * 63 + pic_pal[i] * c) / 128);
    } else if (op == 3) {
        for (int i = 0; i < SETPAL_BYTES; i++)
            demo_dac[i] = (u8)((pic_pal[i] * c) / 64);
    }
    if (op)
        demo_dac_upload();
    return op == 3 && c == 0;
}
