#include "video.h"

static u16 cur_fs;

static void setup_buffer(void)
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
    /* image and black line */
    volatile u32 *p = (volatile u32 *)(0x24000000 + IMG_BYTE);
    for (u32 i = 0; i < (IMG_W * IMG_H + IMG_W) / 4; i++)
        p[i] = 0;
}

void video_flip_request(void)
{
    MARS_VDP_FBCTL = cur_fs ^ 1;
}

void video_flip_wait(void)
{
    while ((MARS_VDP_FBCTL & MARS_VDP_FS) == cur_fs) ;
    cur_fs ^= 1;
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
