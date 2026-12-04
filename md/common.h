/*
 * 68000 side constants. Addresses from marsdev examples/32x-skeleton
 * md_src/common.h (MIT License).
 */
#define Z80_RAM         0xA00000
#define Z80_BUS_REQ     0xA11100
#define Z80_RESET       0xA11200

#define IO_BASE         0xA10000
#define IO_VERSION      (IO_BASE+1)     /* bit 6: 1 = PAL console */
#define IO_CTRL1        (IO_BASE+9)
#define IO_CTRL2        (IO_BASE+11)
#define IO_DATA1        (IO_BASE+3)
#define IO_DATA2        (IO_BASE+5)

#define VDP_DATA_PORT   0xC00000
#define VDP_CTRL_PORT   0xC00004

#define VRAM_ADDR_CMD   0x40000000
#define CRAM_ADDR_CMD   0xC0000000

/* 68000 side 32X interrupt control: bit 0 = CMD interrupt to the master SH2,
 * bit 1 = to the slave (d32xr src-md/crt0.s: move.w #0x0003,0xA15102
 * "assert CMD INT to both SH2s", #0x0001 = primary only) */
#define MARS_INT_CTRL   0xA15102

/* 32X communication registers seen from the 68000 */
#define MARS_COMM0      0xA15120
#define MARS_COMM2      0xA15122
#define MARS_COMM4      0xA15124
#define MARS_COMM6      0xA15126
#define MARS_COMM8      0xA15128
#define MARS_COMM10     0xA1512A
#define MARS_COMM12     0xA1512C
#define MARS_COMM14     0xA1512E

/* COMM register use after start-up: common/sound_ipc.h (sound link).
 * COMM8 = pad 1 (read_pad1 format), written by the 68000.
 * COMM0 / COMM4 are the start-up handshake ("M_OK" / "S_OK"). */
#define JoypadState     MARS_COMM8
#define SoundSlaveRegs  MARS_COMM12     /* COMM12/14: slave-owned, cleared at boot */

#ifdef __ASSEMBLER__
#define PAUSE_Z80       move.w #0x100,(Z80_BUS_REQ)
#define RESUME_Z80      move.w #0x000,(Z80_BUS_REQ)
#endif
