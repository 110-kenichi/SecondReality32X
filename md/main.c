/*
 * 68000 main loop: music sequencer and pad.
 *
 * - Plays MUSIC0 with the STMIK-compatible player (md/player.c) and keeps up
 *   to QUEUE_TICKS tick records queued for the slave SH2 mixer (md/sound.c).
 *   The mixer's sample clock sets the tempo; this loop only keeps the queue
 *   filled.
 * - Every MD VBlank it publishes pad 1 in COMM8.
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

__attribute__((noreturn))
void main(void)
{
    const u32 *dir = (const u32 *)rom(DATA_BASE);
    if (dir[0] != DATA_MAGIC || dir[1] <= DATA_MUSIC0)
        halt(0x000E);                                   /* red */
    const u8 *e = (const u8 *)&dir[2] + DATA_MUSIC0 * DIR_ENTRY_SIZE;
    u32 song = *(const u32 *)e;
    u8 pan = e[8];

    if (!zinitmodule(rom(song)))
        halt(0x00E0);                                   /* green */

    backdrop(0x00EE);                       /* yellow: waiting for the mixer */
    sound_wait_ready();
    backdrop(0x0000);                       /* black: running */
#ifdef TESTPAT
    zplaysong(0);
#else
    static const u8 start_order[PART_COUNT] = PART_START_ORDER_INIT;
    zplaysong(start_order[START_PART]);     /* common/parts.h */
#endif
    sound_start_song(song, pan);

    u16 vblank = 0;
    for (;;) {
        /* VDP status bit 3 = VBlank; pad 1 on its rising edge.
         * (68000 interrupts stay off, as in the skeleton.) */
        u16 vb = *vdp_ctrl & 8;
        if (vb && !vblank)
            *comm8 = read_pad1();
        vblank = vb;

        if (sound_queue_room())
            sound_tick();
    }
}
