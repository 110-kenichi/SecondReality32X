/*
 * 68000 main loop: music sequencer and pad.
 *
 * - Plays MUSIC0 with the STMIK-compatible player (md/player.c) and keeps up
 *   to QUEUE_TICKS tick records queued for the slave SH2 mixer (md/sound.c).
 *   The mixer's sample clock sets the tempo; this loop only keeps the queue
 *   filled.
 * - Measurement build (TESTPAT): every MD VBlank it publishes pad 1 in COMM8.
 * - Demo build: COMM8 is the master's music request (common/parts.h MUSREQ),
 *   started like U2.ASM restartmus.
 *
 * All 68000 code except start-up runs from Work RAM (md/md.ld) so the 68000
 * does not hold the cartridge bus while the SH2s read ROM.
 */
#include "music.h"
#include "sound_ipc.h"
#include "common.h"
#include "parts.h"

static volatile u16 *const comm8 = (volatile u16 *)MARS_COMM8;
static volatile u16 *const vdp_ctrl = (volatile u16 *)VDP_CTRL_PORT;

extern u16 read_pad1(void);

/* ROM data directory (common/sound_ipc.h), read through the 68000 window */
static const u8 *rom(u32 offset)
{
    return (const u8 *)(MD_ROM_WINDOW + offset);
}

/* MD backdrop colour (CRAM 0): start-up stage or error code, see AGENTS.md */
static void backdrop(u16 color)
{
    *(volatile u32 *)VDP_CTRL_PORT = CRAM_ADDR_CMD;
    *(volatile u16 *)VDP_DATA_PORT = color;
}

static void halt(u16 color)
{
    backdrop(color);
    for (;;) ;
}

/* 68000 address of ROM data at `offset`: the fixed window below 512 KB,
 * else the bank window with the bank register set (common/sound_ipc.h;
 * make_data.py keeps each song's 68000 part inside one of them) */
static const u8 *rom_data(u32 offset)
{
    if (offset < MD_ROM_LIMIT)
        return rom(offset);
    *(volatile u16 *)MD_BANK_REG = (u16)(offset >> 20);
    return (const u8 *)(MD_BANK_WINDOW + (offset & 0xFFFFFUL));
}

/* U2.ASM restartmus (:348-397): stop, load module `song`, play from
 * `order`. Red / green backdrop = bad ROM data. */
static void start_music(u32 song, u32 order, int carry)
{
    const u32 *dir = (const u32 *)rom(DATA_BASE);
    u32 index = song ? DATA_MUSIC1 : DATA_MUSIC0;
    if (dir[0] != DATA_MAGIC || dir[1] <= index)
        halt(0x000E);                                   /* red */
    const u8 *e = (const u8 *)&dir[2] + index * DIR_ENTRY_SIZE;
    u32 ofs = *(const u32 *)e;
    zstopsong();
    if (!zinitmodule(rom_data(ofs)))
        halt(0x00E0);                                   /* green */
    zplaysong((int)order);
    if (carry)
        zcarrystate((int)order);            /* first part only */
    sound_start_song(ofs, e[8]);
}

__attribute__((noreturn))
void main(void)
{
    backdrop(0x00EE);                       /* yellow: waiting for the mixer */
    sound_wait_ready();
    backdrop(0x0000);                       /* black: running */
#ifdef TESTPAT
    start_music(0, 0, 0);
#else
    static const u8 start_order[PART_COUNT] = PART_START_ORDER_INIT;
    static const u8 start_song[PART_COUNT] = PART_START_SONG_INIT;
    start_music(start_song[START_PART], start_order[START_PART], 1);
    /* master's requests (parts.h MUSREQ). The master writes 0 when it
     * starts, long before the mixer is ready (sound_wait_ready above), so
     * request number 0 = none. */
    u16 req = 0;
#endif

#ifdef TESTPAT
    u16 vblank = 0;
#endif
    for (;;) {
#ifdef TESTPAT
        /* VDP status bit 3 = VBlank; pad 1 on its rising edge.
         * (68000 interrupts stay off, as in the skeleton.) */
        u16 vb = *vdp_ctrl & 8;
        if (vb && !vblank)
            *comm8 = read_pad1();
        vblank = vb;
#else
        u16 r = *comm8;
        if ((r ^ req) & 0xF000) {           /* a new request number */
            req = r;
            start_music((r >> 8) & 1, r & 0xFF, 0);   /* restartmus */
        }
#endif
        if (sound_queue_room())
            sound_tick();
    }
}
