/*
 * BEGLOGO: the title picture fades in from white.
 * Original: reference/SecondReality/BEG/BEG.C (run as BEGLOGO.EXE,
 * MAIN/U2.ASM:67), picture SRTITLE.UP (320x400), shown here at 320x200
 * (tools/make_data.py: every other line, as decided for the 400-line parts).
 *
 * BEG.C, step by step:
 *   :22-23  memset(vram,15,...)          whole screen = colour 15
 *   :24     32 x dis_waitb()             32 frames (70 Hz)
 *   :25-33  colours 0..254 = 63,63,63, colour 255 = 0
 *   :34-37, :55-63  overscan (border) = colour 255
 *   :72-78  draw the picture (palette still white: not visible)
 *   :80-85  for c = 0..128: pal2 = ((128-c)*63 + palette*c)/128,
 *           dis_waitb(), setpalarea(pal2,0,254)   (129 frames)
 *   :86     setpalarea(palette,0,254)
 * The part then ends (U2.ASM:806-821 starts MUSIC1 and GLENZ).
 *
 * setpalarea (BEG/ASM.ASM:94-115) writes count*2 + first bytes to the DAC
 * from colour `first`: (0,254) writes 508 bytes, colours 0..168 and the red
 * of 169. The picture uses colours up to 79 only, so this does not change
 * what is seen; it is kept as written.
 *
 * Palette before the part: the previous part (PAM) ends on its fade level
 * 63, all components 63 (PAM/OUTTAA.C:21-25 wfade[41..44] = 63, :36-37
 * pal[63*768 + i] = 63). So the screen is white from the start.
 *
 * Timing: one c per 70 Hz frame (sh/demo.c gives 70/60 per VBlank). The
 * time the original took to draw the picture (CPU bound, not counted in
 * frames) is not added; counting resumes after the picture is drawn here.
 */
#include "demo.h"
#include "video.h"
#include "sound_ipc.h"

#define DATA_BEGPIC   1      /* tools/make_data.py: palette (768, 0..63) + 320x200 */
#define SETPAL_BYTES  (254 * 2 + 0)     /* setpalarea(...,0,254), see above */

static const u8 *pic_pal, *pic_pixels;
static u32 f70;              /* 70 Hz frames since the part started */
static u32 fade_e;           /* dis_waitb() calls since the picture was drawn */
static int phase;            /* 0 white, 1 fade, 2 done */

static void draw_picture(void)
{
    /* 32-bit reads from ROM, 32-bit writes to the frame buffer (AGENTS.md) */
    const u32 *src = (const u32 *)pic_pixels;
    for (int y = 0; y < IMG_H; y++) {
        volatile u32 *d = (volatile u32 *)IMG_LINE(y);
        for (int i = 0; i < IMG_W / 4; i++)
            d[i] = *src++;
    }
}

void beglogo_init(void)
{
    const u8 *d = demo_data(DATA_BEGPIC, 0);
    pic_pal = d;
    pic_pixels = d + 768;

    for (int i = 0; i < 768; i++)       /* PAM's last palette: all 63 */
        demo_dac[i] = 63;
    demo_dac_upload();
    for (int k = 0; k < 2; k++) {       /* both buffers: colour 15, border 255 */
        video_fill(15);
        video_set_border(255);
        video_flip();
    }
    f70 = 0;
    phase = 0;
}

int beglogo_frame(u32 steps70)
{
    f70 += steps70;
    if (phase == 0) {
        if (f70 < 32)
            return 0;
        for (int i = 0; i < 255 * 3; i++)
            demo_dac[i] = 63;
        demo_dac[765] = demo_dac[766] = demo_dac[767] = 0;
        demo_dac_upload();
        for (int k = 0; k < 2; k++) {
            draw_picture();
            video_flip();
        }
        phase = 1;
        fade_e = 0;
        return 0;
    }
    if (phase == 1) {
        /* the k-th dis_waitb() after drawing is followed by c = k - 1;
         * right after c = 128 comes the final palette (BEG.C:80-86) */
        /* the VBlanks spent drawing above are not counted (the original's
         * drawing time is not in frames): the first call after it is the
         * first dis_waitb() */
        fade_e = fade_e ? fade_e + steps70 : 1;
        u32 c = fade_e - 1;
        if (c >= 128) {
            for (int i = 0; i < SETPAL_BYTES; i++)
                demo_dac[i] = pic_pal[i];
            demo_dac_upload();
            phase = 2;
            return 1;
        }
        for (int i = 0; i < SETPAL_BYTES; i++)
            demo_dac[i] = (u8)(((128 - c) * 63 + pic_pal[i] * c) / 128);
        demo_dac_upload();
        return 0;
    }
    return 1;
}
