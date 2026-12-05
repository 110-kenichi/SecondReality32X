/*
 * Sound: 68000 <-> slave SH2 protocol and the ROM data directory.
 * Shared by the 68000 (md/) and the SH2 (sh/) code; plain C, no CPU details.
 * Full description: docs/sound.md.
 */
#ifndef SOUND_IPC_H
#define SOUND_IPC_H

/* ---- ROM data area ------------------------------------------------------
 * tools/fixrom.py puts build/data.bin (tools/make_data.py) at ROM offset
 * DATA_BASE. It starts with a directory:
 *   +0  'SRD1'
 *   +4  u32 entry count
 *   +8  entries of DIR_ENTRY_SIZE bytes: u32 rom offset, u32 size,
 *       u8 pan mask (bit i set = voice i on the right), 3 bytes pad
 * All big-endian. The SH2 reads ROM at 0x02000000 + offset. The 68000 reads
 * the first 512 KB at 0x880000 + offset (fixed window); data from 512 KB on
 * through the 1 MB window 0x900000 + (offset & 0xFFFFF) after writing the
 * MB number (offset >> 20) to the bank set register 0xA15104 (32X hardware
 * manual, 68000 side registers). make_data.py checks that every song's
 * header, orders, instruments and patterns (everything the 68000 reads)
 * either end below 512 KB or start at 512 KB or later inside one MB. */
#define DATA_BASE       0x00040000UL    /* SH2 program must stay below this */
#define DATA_MAGIC      0x53524431UL    /* 'SRD1' */
#define DIR_ENTRY_SIZE  12
#define DATA_MUSIC0     0               /* directory index */
#define DATA_MUSIC1     5               /* directory index */
#define MD_BANK_WINDOW  0x00900000UL    /* 68000 view of the selected MB */
#define MD_BANK_REG     0x00A15104UL
#define MD_ROM_WINDOW   0x00880000UL    /* 68000 view of ROM 0..512K */
#define MD_ROM_LIMIT    0x00080000UL

/* ---- mix rate -----------------------------------------------------------
 * PWM cycle register = round(clk / 22050) + 1 = 1045 for the NTSC SH2 clock
 * 23011361 Hz (d32xr marshw.c:328 Mars_InitPWM, rate 22050 from marssound.c:12).
 * One output sample every 1044 clocks: 23011361 / 1044 = 22041.53 Hz.
 * docs/sound.md "Mix rate" gives the reasons for ~22 kHz. */
#define PWM_CLOCK       23011361UL
#define PWM_CYCLE_REG   1045
#define PWM_PERIOD      1044UL          /* PWM_CYCLE_REG - 1 */

/* Tick length in output samples, exact (no rounding drift):
 * S3M tick = 2.5 / tempo s (STMIK zspeedadjust2 check: A1200 docs/ROADMAP.md
 * "MUSIC0 のテンポ": tempo 120 -> 48.0 ticks/s, 130 -> 52.0 ticks/s).
 * samples per tick = (PWM_CLOCK / PWM_PERIOD) * 2.5 / tempo
 *                  = (PWM_CLOCK * 5) / (2 * PWM_PERIOD * tempo)
 * so each sample adds TICK_INC_PER_TEMPO * tempo to an accumulator and a tick
 * is due when it reaches TICK_UNIT (tempo 120: 459.2 samples). */
#define TICK_UNIT           (PWM_CLOCK * 5UL)       /* 115056805 */
#define TICK_INC_PER_TEMPO  (2UL * PWM_PERIOD)      /* 2088 */

/* Pitch: sample step (16.16) = PITCH_K / period, period in ST3 units with the
 * instrument's c2spd folded in (A1200 player.c st3_period / update_voice).
 * ST3: period 1712 plays at 8363 Hz, so step = 8363 * 1712 / period / rate.
 * PITCH_K = 8363 * 1712 * 65536 * PWM_PERIOD / PWM_CLOCK = 42570032.4
 * (A1200 used 8363 * 7181 for its 15625 Hz rate, the same formula). */
#define PITCH_K         42570032UL

/* ---- COMM registers after start-up --------------------------------------
 * Each register has one writer (two writers on one address can lock up).
 *   COMM0..COMM6  68000  packet payload w0..w3
 *   COMM8         68000  pad 1 (read_pad1 format)
 *   COMM10        68000  packet header: seq << 8 | type << 4 | voice
 *   COMM12        slave  ticks consumed by the mixer (16-bit counter)
 *   COMM14        slave  SND_READY | seq of the last packet taken (ack)
 * Start-up (sh/start.s, md/start.s) uses COMM0 / COMM4 for "M_OK" / "S_OK";
 * the master clears COMM4 to start the slave, after which COMM0..6 belong to
 * the 68000. The 68000 sends nothing until COMM14 shows SND_READY. */
#define COMM_OFS_PAYLOAD    0x00    /* + 2 * i */
#define COMM_OFS_PAD        0x08
#define COMM_OFS_HEADER     0x0A
#define COMM_OFS_CONSUMED   0x0C
#define COMM_OFS_ACK        0x0E

/* Until the slave is ready (COMM14 = SND_READY) it shows how far its
 * start-up got in COMM12; the 68000 shows it as the MD backdrop colour
 * while it waits (md/main.c, AGENTS.md). 0 = the slave has not reached
 * sh/mixer.c mixer_init (the 68000 clears COMM12 at start-up). */
#define SLAVE_STAGE_INIT    1   /* mixer_init: DMA set-up, ROM bench */
#define SLAVE_STAGE_PWM     2   /* PWM set-up and the 2 s ramp */
#define SLAVE_STAGE_DMA     3   /* first buffers, DMA start */

#define SND_READY_MASK  0xFF00
#define SND_READY       0xA500

/* Packet types (header bits 7..4). One packet = header + 4 payload words. */
#define PKT_START   1   /* new song:  w0:w1 = ROM offset of the SRM,
                           w2 = pan mask (bit i = voice i right); silences all */
#define PKT_VOICE   2   /* voice = header bits 2..0:
                           w0 = ins << 8 | gain (gain 0..128, A1200 cur_vol*2)
                           w1 = flags << 8 | step bits 23..16
                           w2 = step bits 15..0
                           w3 = start offset in samples (TRIGGER / SETPOS) */
#define PKT_TICK    3   /* ends one tick: w0 = samples in this tick,
                           w1 = np_ord, w2 = np_row << 8 | np_zplus,
                           w3 = np_zinfo << 8 | playing */

/* PKT_VOICE flags (w1 bits 15..8) */
#define VF_ACTIVE   0x01    /* voice sounds (A1200 MixVoice.active) */
#define VF_TRIGGER  0x02    /* restart: pos = offset, clears "ended" */
#define VF_SETPOS   0x04    /* pos = offset only (Oxx without note, Qxy);
                               does not clear "ended" (A1200 player.c) */

/* The 68000 keeps at most this many ticks queued ahead of the mixer
 * (produced - COMM12). 8 ticks = 167 ms at tempo 120. */
#define QUEUE_TICKS 8

#endif
