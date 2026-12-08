/*
 * 32X frame buffer: 8bpp packed pixel, 320x224 NTSC, with the 320x200 image
 * in the middle (design doc "画面").
 *
 *   word 0x000..0x0FF  line table (one word address per display line)
 *   byte 0x200         image line 0 (200 lines x 320 bytes = 64,000 bytes)
 *   byte 0xFC00        one black line (320 bytes) used by the 12 lines above
 *                      and the 12 lines below the image: (224 - 200) / 2 = 12
 *
 * The SH2 always sees the frame buffer that is not displayed at 0x24000000.
 */
#ifndef VIDEO_H
#define VIDEO_H

#include "hw.h"

#define IMG_W        320
#define IMG_H        200
#define DISP_H       224
#define IMG_TOP      ((DISP_H - IMG_H) / 2)          /* 12 */
#define IMG_BYTE     0x200                           /* after the line table */
#define BLACK_BYTE   (IMG_BYTE + IMG_W * IMG_H)      /* 0xFC00 */

/* back buffer image line y (0..199), cache-through by address */
#define IMG_LINE(y)  ((volatile u8 *)0x24000000 + IMG_BYTE + (u32)(y) * IMG_W)

void video_init(void);              /* master only */
void video_set_palette(const u16 *pal, int first, int n);
void video_flip_request(void);      /* swap at the next VBlank */
void video_flip_wait(void);         /* wait until the swap happened */
int  video_is_ntsc(void);
void video_flip(void);              /* request + wait */
void video_flip_settle(void);       /* wait for a swap still pending */
int  video_fs_mismatch(void);       /* measurement: shown buffer != last flip */
void video_fill(u8 c);              /* back buffer image = c (VDP fill) */
void video_set_border(u8 c);        /* back buffer border line = c */
void video_std_lines(void);         /* back buffer line table = the layout above */
void video_std_lines_both(void);    /* both buffers (the shown one at the next swap) */

#endif
