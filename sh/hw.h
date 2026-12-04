/*
 * 32X / SH7604 registers used by the SH2 code.
 * Addresses and bit names follow marsdev examples/32x-skeleton sh_src/mars.h
 * (MIT License).
 */
#ifndef HW_H
#define HW_H

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned long u32;
typedef signed char s8;
typedef signed short s16;
typedef signed long s32;

/* SH2 address space: 0x0xxxxxxx is cached, 0x2xxxxxxx is cache-through. */
#define CACHE_THROUGH(p)   ((void *)((u32)(p) | 0x20000000))

#define MARS_REG16(off)    (*(volatile u16 *)(0x20004000 + (off)))
#define MARS_REG32(off)    (*(volatile u32 *)(0x20004000 + (off)))

#define MARS_SYS_INTMSK    MARS_REG16(0x00)   /* bit 15 FM: SH2 owns the VDP */
#define MARS_COMM8         MARS_REG16(0x28)   /* pad 1 (written by 68000) */
#define MARS_COMM10        MARS_REG16(0x2A)   /* MD IO version (written by 68000) */
#define MARS_COMM12        MARS_REG32(0x2C)   /* VBlank counter (written by 68000) */

#define MARS_VDP_DISPMODE  MARS_REG16(0x100)
#define MARS_VDP_FBCTL     MARS_REG16(0x10A)
#define MARS_CRAM          ((volatile u16 *)0x20004200)
#define MARS_FRAMEBUFFER   ((volatile u16 *)0x24000000)

#define MARS_SH2_ACCESS_VDP 0x8000
#define MARS_NTSC_FORMAT    0x8000   /* DISPMODE bit 15 (read only) */
#define MARS_224_LINES      0x0000
#define MARS_VDP_MODE_256   0x0001
#define MARS_VDP_PEN        0x2000   /* FBCTL: palette access enabled */
#define MARS_VDP_FS         0x0001   /* FBCTL: frame buffer select */

#define COLOR(r, g, b)     ((u16)(((r) & 31) | ((g) & 31) << 5 | ((b) & 31) << 10))

/* SH7604 free-running timer (one per CPU) */
#define SH2_FRT_TIER       (*(volatile u8 *)0xFFFFFE10)
#define SH2_FRT_FRCH       (*(volatile u8 *)0xFFFFFE12)
#define SH2_FRT_FRCL       (*(volatile u8 *)0xFFFFFE13)
#define SH2_FRT_TCR        (*(volatile u8 *)0xFFFFFE16)

/* pad bits (md/start.s read_pad1) */
#define PAD_UP     0x0001
#define PAD_DOWN   0x0002
#define PAD_LEFT   0x0004
#define PAD_RIGHT  0x0008
#define PAD_B      0x0010
#define PAD_C      0x0020
#define PAD_A      0x0040
#define PAD_START  0x0080

#endif
