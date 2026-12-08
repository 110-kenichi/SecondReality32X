#include "video.h"

static u16 cur_fs;
static int requested;       /* a swap requested and not waited for */
static int std_front;       /* the shown buffer's line table: usual at the next swap */

/* the back buffer's line table for the layout above (a part that moves
 * the lines, ALKU, puts it back with this) */
void video_std_lines(void)
{
    volatile u16 *fb = MARS_FRAMEBUFFER;
    /* line table: word addresses */
    for (int i = 0; i < DISP_H; i++) {
        int y = i - IMG_TOP;
        u32 byte = (y >= 0 && y < IMG_H) ? IMG_BYTE + (u32)y * IMG_W : BLACK_BYTE;
        fb[i] = (u16)(byte >> 1);
    }
    for (int i = DISP_H; i < 256; i++)
        fb[i] = BLACK_BYTE >> 1;
}

static void setup_buffer(void)
{
    video_std_lines();
    /* image and black line */
    volatile u32 *p = (volatile u32 *)(0x24000000 + IMG_BYTE);
    for (u32 i = 0; i < (IMG_W * IMG_H + IMG_W) / 4; i++)
        p[i] = 0;
}

void video_flip_request(void)
{
    MARS_VDP_FBCTL = cur_fs ^ 1;
    requested = 1;
}

void video_flip_wait(void)
{
    while ((MARS_VDP_FBCTL & MARS_VDP_FS) == cur_fs) ;
    cur_fs ^= 1;
    requested = 0;
    if (std_front) {        /* video_std_lines_both: the other buffer now */
        video_std_lines();
        std_front = 0;
    }
}

/* Between parts (sh/demo.c): both buffers' line tables to the usual
 * layout, without showing anything: the back buffer now, the shown one
 * right after the next swap (before the part writes into it). The
 * images are left as they are (GLENZ goes on from BEGLOGO's picture). */
void video_std_lines_both(void)
{
    video_std_lines();
    std_front = 1;
}

/* between parts: a swap the last part requested and returned without
 * waiting for (RAYSCRL ends so) is waited for here, so the next part's
 * first fill and flip go to the back buffer (2026-12-06 hardware: after
 * RAYSCRL, 3DSINFLD's init cleared one buffer only; its two flips were
 * the pending one and one more) */
void video_flip_settle(void)
{
    if (requested)
        video_flip_wait();
}

/* measurement: the displayed buffer is not the one the last flip chose */
int video_fs_mismatch(void)
{
    return (MARS_VDP_FBCTL & MARS_VDP_FS) != cur_fs;
}

void video_init(void)
{
    while (!(MARS_SYS_INTMSK & MARS_SH2_ACCESS_VDP)) ;
    MARS_VDP_DISPMODE = MARS_224_LINES | MARS_VDP_MODE_256;
    cur_fs = MARS_VDP_FBCTL & MARS_VDP_FS;
    /* set up both buffers (same sequence as the skeleton Hw32xInit) */
    for (int k = 0; k < 2; k++) {
        video_flip_request();
        video_flip_wait();
        setup_buffer();
    }
}

void video_set_palette(const u16 *pal, int first, int n)
{
    for (int i = 0; i < n; i++) {
        while (!(MARS_VDP_FBCTL & MARS_VDP_PEN)) ;
        MARS_CRAM[first + i] = pal[i];
    }
}

int video_is_ntsc(void)
{
    return (MARS_VDP_DISPMODE & MARS_NTSC_FORMAT) != 0;
}

void video_flip(void)
{
    video_flip_request();
    video_flip_wait();
}

/* Whole image of the back buffer = c, by the VDP's auto fill (AGENTS.md:
 * screen clears use the VDP fill, 3280 FRT counts on hardware against 6280
 * for the master's 32-bit writes). 125 fills of 256 words. */
void video_fill(u8 c)
{
    for (u32 b = 0; b < IMG_W * IMG_H / 512; b++) {
        while (MARS_VDP_FBCTL & MARS_VDP_FEN) ;
        MARS_VDP_FILLEN = 255;
        MARS_VDP_FILADR = (u16)((IMG_BYTE >> 1) + b * 256);
        MARS_VDP_FILDAT = (u16)(c << 8 | c);
    }
    while (MARS_VDP_FBCTL & MARS_VDP_FEN) ;
}

/* The line shown above and below the image (12 lines each) in the back
 * buffer: colour index c. */
void video_set_border(u8 c)
{
    volatile u32 *p = (volatile u32 *)(0x24000000 + BLACK_BYTE);
    u32 w = c * 0x01010101u;
    for (int i = 0; i < IMG_W / 4; i++)
        p[i] = w;
}
