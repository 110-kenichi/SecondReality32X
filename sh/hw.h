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
/* Code run from SDRAM (copied with .data at start-up): a cache line missed
 * there is refilled from SDRAM, not from ROM (about 1.3 FRT counts a byte,
 * sh/mixer.c rom_bench). For loops on the slave, whose PWM mixer streams
 * samples through the cache between them (2026-12-05 hardware: the slave's
 * half of a MNTSCRL scr took as long as the whole on one CPU; moving it
 * here did not shorten it: the time was the mixer interrupt itself). */
#define RAMCODE            __attribute__((section(".data.ramcode")))
/* A table a loop reads, kept in SDRAM: GCC puts a table that is never
 * written into .rodata (ROM) even when it is not const. */
#define RAMDATA            __attribute__((section(".data.ramdata")))
#define ROM_SH2_BASE       0x02000000UL     /* cartridge ROM, cached */
/* Drop every line of this CPU's cache. The cache is write-through, so
 * nothing is lost; the next reads come from memory (what the other SH2
 * wrote). The steps (user instruction 2026-12-09; SH7604 Hardware Manual
 * ADE-602-085C Rev. 4.0):
 *  - 8.4.6 Cache Initialization (p. 224): with the cache enabled, reads
 *    go on from the cache during the CCR write; "To do a proper purge,
 *    write 0 to CCR's CE bit, then disable the cache and purge."
 *  - Figure 8.12 (p. 226): CE off, then CP, then CE on.
 *  - Section 3 frequency modification sample (p. 57): CE off, a dummy
 *    read of CCR, then CP.
 *  - 8.2 (p. 214-215): CP reads 0, back to 0 when the purge is done.
 * So: CE off, read back, CP (cache still off), read back, CE on, read
 * back; the other CCR bits as they were (TW, OD, ID, way bits). A
 * compiler memory barrier before and after: no load or store moved across
 * the purge. (Before 2026-12-09: one write of 0x11, purge with the cache
 * on; U2A's stop, sh/visu.c, came after such a purge.) */
#define SH2_CCR_REG (*(volatile u8 *)0xFFFFFE92)
static inline void cache_purge(void)
{
    __asm__ volatile ("" ::: "memory");
    u8 v = SH2_CCR_REG & (u8)~0x11;     /* CE and CP off, the rest kept */
    SH2_CCR_REG = v;                    /* cache off */
    (void)SH2_CCR_REG;
    SH2_CCR_REG = v | 0x10;             /* purge (CP), cache still off */
    (void)SH2_CCR_REG;
    SH2_CCR_REG = v | 0x01;             /* cache on (CE) */
    (void)SH2_CCR_REG;
    __asm__ volatile ("" ::: "memory");
}

#define MARS_REG16(off)    (*(volatile u16 *)(0x20004000 + (off)))
#define MARS_REG32(off)    (*(volatile u32 *)(0x20004000 + (off)))

#define MARS_SYS_INTMSK    MARS_REG16(0x00)   /* bit 15 FM: SH2 owns the VDP */
/* COMM registers: who writes which is in common/sound_ipc.h */
#define MARS_COMM(ofs)     MARS_REG16(0x20 + (ofs))
#define MARS_COMM8         MARS_REG16(0x28)   /* TESTPAT: pad 1 (68000); demo: music request (master, parts.h) */

/* 32X interrupt mask (low byte of 0x20004000, separate per CPU):
 * V = 0x08 (master, sh/vbl.h), CMD = 0x02 (d32xr crt0.s:851 "cmd enabled") */
#define MARS_INTMASK_LO    (*(volatile u8 *)0x20004001)
#define MARS_INT_V         0x08
#define MARS_INT_CMD       0x02

/* PWM (marsdev 32x-skeleton mars.h; use: d32xr marshw.c Mars_InitPWM) */
#define MARS_PWM_CTRL      MARS_REG16(0x30)
#define MARS_PWM_CYCLE     MARS_REG16(0x32)
#define MARS_PWM_STEREO_ADDR 0x20004034    /* long write = left (0x34), right (0x36) */
#define MARS_PWM_MONO      MARS_REG16(0x38)   /* bit 15 on read: FIFO full */
#define MARS_PWM_LEFT      MARS_REG16(0x34)   /* bit 14 on read: left FIFO empty
                                                 (ares md/m32x/io-external.cpp:101-104) */

#define MARS_VDP_DISPMODE  MARS_REG16(0x100)
#define MARS_VDP_FBCTL     MARS_REG16(0x10A)
/* dot shift (32X VDP register 0x4102, bit 0 SFT; ares md/m32x/vdp.cpp:43
 * reads byte address * 2 + x + dotshift): 1 shows each line from the
 * byte after its line table address. Latched each line, not swapped with
 * the buffers: write it right after a flip. */
#define MARS_VDP_SHIFT     MARS_REG16(0x102)
/* 32X VDP auto fill (ares md/m32x/vdp.cpp M32X::VDP::fill and io-internal.cpp,
 * register addresses as d32xr 32x.h:67-69, FEN = FBCTL bit 1 as 32x.h:92):
 *   FILLEN = words - 1 (8 bits: up to 256 words), FILADR = word address,
 *   writing FILDAT starts the fill; only the low 8 bits of the address count
 *   up, so one fill stays inside a 256-word block. FEN = 1 while it runs; the
 *   SH2 must not touch the frame buffer then. */
#define MARS_VDP_FILLEN  MARS_REG16(0x104)
#define MARS_VDP_FILADR  MARS_REG16(0x106)
#define MARS_VDP_FILDAT  MARS_REG16(0x108)
#define MARS_VDP_FEN     0x0002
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

/* SH7604 DMA controller channel 1 and interrupt priority
 * (marsdev 32x-skeleton mars.h) */
#define SH2_DMA_SAR1       (*(volatile u32 *)0xFFFFFF90)
#define SH2_DMA_DAR1       (*(volatile u32 *)0xFFFFFF94)
#define SH2_DMA_TCR1       (*(volatile u32 *)0xFFFFFF98)
#define SH2_DMA_CHCR1      (*(volatile u32 *)0xFFFFFF9C)
#define SH2_DMA_VCR1       (*(volatile u32 *)0xFFFFFFA8)
#define SH2_DMA_DRCR1      (*(volatile u8 *)0xFFFFFE72)
#define SH2_DMA_DMAOR      (*(volatile u32 *)0xFFFFFFB0)
#define SH2_INT_IPRA       (*(volatile u16 *)0xFFFFFEE2)

/* pad bits (md/start.s read_pad1) */
#define PAD_UP     0x0001
#define PAD_DOWN   0x0002
#define PAD_LEFT   0x0004
#define PAD_RIGHT  0x0008
#define PAD_B      0x0010
#define PAD_C      0x0020
#define PAD_A      0x0040
#define PAD_START  0x0080

/* SH7604 division unit, 32 / 32 signed (SH7604 hardware manual, DIVU:
 * DVSR 0xFFFFFF00, DVDNT 0xFFFFFF04; the read waits for the result,
 * 39 cycles). Same result as C's / (toward zero). Not for code that an
 * interrupt using the unit can cut into. */
static inline s32 hw_div(s32 n, s32 d)
{
    *(volatile s32 *)0xFFFFFF00 = d;
    *(volatile s32 *)0xFFFFFF04 = n;
    return *(volatile s32 *)0xFFFFFF04;
}

#endif
