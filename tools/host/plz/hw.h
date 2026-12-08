#ifndef HW_H
#define HW_H
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned int u32;
typedef signed char s8; typedef signed short s16; typedef signed int s32;
#define MARS_FRAMEBUFFER ((volatile u16 *)0x24000000)
#define RAMCODE
#define CACHE_THROUGH(x) (x)
static inline void cache_purge(void) {}
#define RAMDATA
static inline s32 hw_div(s32 n, s32 d) { return n / d; }   /* sh/hw.h: same as C's / */
#endif
