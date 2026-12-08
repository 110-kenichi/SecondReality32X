#ifndef HW_H
#define HW_H
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32;
typedef signed char s8; typedef signed short s16; typedef signed int s32;
#define MARS_FRAMEBUFFER ((volatile u16 *)0x24000000)
#define RAMCODE
#define RAMDATA
#define CACHE_THROUGH(x) (x)
static inline void cache_purge(void) {}
static inline s32 hw_div(s32 n, s32 d) { return n / d; }
#define COLOR(r, g, b) ((u16)(((r) & 31) | ((g) & 31) << 5 | ((b) & 31) << 10))
/* the VDP registers the part uses (host emulation in harness.c) */
extern u16 host_sft, host_fillen, host_filadr, host_fildat;
u16 host_fbctl(void);
#define MARS_VDP_SHIFT   host_sft
#define MARS_VDP_FILLEN  host_fillen
#define MARS_VDP_FILADR  host_filadr
#define MARS_VDP_FILDAT  host_fildat
#define MARS_VDP_FBCTL   (host_fbctl())
#define MARS_VDP_FEN     0x0002
#endif
