#ifndef HW_H
#define HW_H
#include <stdint.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32;
typedef int8_t s8; typedef int16_t s16; typedef int32_t s32;
#define COLOR(r,g,b) ((u16)((b)<<10|(g)<<5|(r)))
static inline void cache_purge(void) {}
#define RAMDATA
static inline s32 hw_div(s32 n, s32 d) { return n / d; }   /* sh/hw.h: same as C's / */
#endif
#define CACHE_THROUGH(p) ((void *)(p))
#define RAMCODE
