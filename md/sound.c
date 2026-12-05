/*
 * 68000 side of the sound link (protocol: common/sound_ipc.h, docs/sound.md).
 *
 * sound_tick() runs the player one tick, sends the voices that changed and
 * then a PKT_TICK record carrying the tick's length in output samples. The
 * slave SH2 mixer plays exactly that many samples before it applies the next
 * record, so the tempo is counted in output samples, not in VBlanks.
 *
 * Packets go through COMM0..COMM6 (payload) and COMM10 (header); the 68000
 * then raises the slave's CMD interrupt and waits for the slave to echo the
 * sequence number in COMM14 before it writes the next packet.
 */
#include "music.h"
#include "sound_ipc.h"
#include "common.h"

#ifndef COMM         /* (tools/host_render.c replaces these two) */
#define COMM(ofs)   (*(volatile u16 *)(MARS_COMM0 + (ofs)))
#define MARS_INTCTL (*(volatile u16 *)MARS_INT_CTRL)
#endif
#define INT_SLAVE   0x0002  /* MARS_INT_CTRL bit 1 = CMD interrupt to the slave */

/* The SH2s handled a VRES (reset button) after this 68000 start-up had
 * already taken their M_OK / S_OK: they wait again in sh/start.s
 * mstart / sstart for the 68000 to clear COMM0. Run the 68000 start-up
 * again (md/start.s _start). After start-up COMM0..6 only carry packets,
 * which never hold both words: a VOICE w0 has an instrument number in its
 * high byte (MUSIC0 has fewer than 0x4D), a TICK w0 is a sample count. */
#ifndef SH2_RESET_CHECK
extern void _start(void) __attribute__((noreturn));
static void sh2_reset_check(void)
{
    if (*(volatile u32 *)MARS_COMM0 == 0x4D5F4F4B &&        /* M_OK */
        *(volatile u32 *)MARS_COMM4 == 0x535F4F4B)          /* S_OK */
        _start();
}
#define SH2_RESET_CHECK() sh2_reset_check()
#endif

/* MD backdrop while waiting for the slave (stage in COMM12, sound_ipc.h):
 * yellow = not in mixer_init yet, white = DMA set-up / ROM bench,
 * orange = PWM ramp, grey = first buffers. */
#ifndef SLAVE_STAGE_SHOW
static void slave_stage_show(u16 stage)
{
    static const u16 col[4] = { 0x00EE, 0x0EEE, 0x006E, 0x0888 };
    *(volatile u32 *)VDP_CTRL_PORT = CRAM_ADDR_CMD;
    *(volatile u16 *)VDP_DATA_PORT = col[stage & 3];
}
#define SLAVE_STAGE_SHOW(s) slave_stage_show(s)
#endif

static u8 seq;              /* header seq of the last packet sent */
static u16 produced;        /* ticks sent */
static u32 tick_acc;        /* 0 .. TICK_UNIT-1, see common/sound_ipc.h */

/* what the mixer has been told, per voice */
static struct {
    u8 active, ins, gain, valid;
    u32 step;
} sent[8];

static void send(u8 type, u8 voice, u16 w0, u16 w1, u16 w2, u16 w3)
{
    while ((COMM(COMM_OFS_ACK) & 0x00FF) != seq)    /* previous one taken */
        SH2_RESET_CHECK();
    COMM(COMM_OFS_PAYLOAD + 0) = w0;
    COMM(COMM_OFS_PAYLOAD + 2) = w1;
    COMM(COMM_OFS_PAYLOAD + 4) = w2;
    COMM(COMM_OFS_PAYLOAD + 6) = w3;
    seq++;
    COMM(COMM_OFS_HEADER) = (u16)((u16)seq << 8 | type << 4 | voice);
    MARS_INTCTL = INT_SLAVE;
}

void sound_wait_ready(void)
{
    while ((COMM(COMM_OFS_ACK) & SND_READY_MASK) != SND_READY) {
        SH2_RESET_CHECK();
        SLAVE_STAGE_SHOW(COMM(COMM_OFS_CONSUMED));
    }
    seq = (u8)COMM(COMM_OFS_ACK);
    produced = COMM(COMM_OFS_CONSUMED);
}

void sound_start_song(u32 rom_offset, u8 pan_mask)
{
    for (int i = 0; i < 8; i++)
        sent[i].valid = 0;
    tick_acc = 0;
    send(PKT_START, 0, (u16)(rom_offset >> 16), (u16)rom_offset, pan_mask, 0);
}

int sound_queue_room(void)
{
    SH2_RESET_CHECK();
    return (u16)(produced - COMM(COMM_OFS_CONSUMED)) < QUEUE_TICKS;
}

/* Samples until the next tick at the current tempo (A1200 audio.c
 * fill_buffer: n = ceil((TICK_UNIT - acc) / inc), tempo 0 -> 125). */
static u16 tick_samples(void)
{
    u32 tempo = np_tempo ? np_tempo : 125u;
    u32 inc = TICK_INC_PER_TEMPO * tempo;
    u32 n = (TICK_UNIT - tick_acc + inc - 1) / inc;
    tick_acc = tick_acc + n * inc - TICK_UNIT;
    return (u16)n;
}

/* Advance the model of the mixer's sample position by n samples. Same
 * integer steps as the mixer (sh/mixer.c) and the A1200 mixer (audio.c
 * mix_range): per sample pos += step; when pos >= end << 16 a looping
 * sample restarts at loop_start << 16, any other sample stops (ended). */
static void voice_advance(MixVoice *v, u32 n)
{
    if (!v->active || !n)
        return;
    u32 end = (v->loop ? v->loop_end : v->length) << 16;
    if (v->pos >= end) {        /* cannot happen after a trigger; be safe */
        v->pos = 0;
        return;
    }
    u32 left = end - v->pos;
    u32 adv = n * v->step;
    if (adv < left) {
        v->pos += adv;
        return;
    }
    if (!v->loop) {
        v->active = 0;
        v->ended = 1;
        v->pos = 0;
        return;
    }
    /* first wrap after k0 samples, then every k samples from loop_start */
    u32 k0 = (left + v->step - 1) / v->step;
    u32 span = end - (v->loop_start << 16);
    u32 k = (span + v->step - 1) / v->step;
    n = (n - k0) % k;
    v->pos = (v->loop_start << 16) + n * v->step;
}

void sound_tick(void)
{
    for (int i = 0; i < 8; i++) {
        mix_voices[i].trigger = 0;
        mix_voices[i].setpos = 0;
    }
    player_tick();

    for (int i = 0; i < 8; i++) {
        MixVoice *v = &mix_voices[i];
        u8 flags = 0;
        if (v->active)
            flags |= VF_ACTIVE;
        if (v->trigger)
            flags |= VF_TRIGGER;
        else if (v->setpos)
            flags |= VF_SETPOS;
        if (!(flags & (VF_TRIGGER | VF_SETPOS)) && sent[i].valid &&
            sent[i].active == v->active &&
            (!v->active || (sent[i].ins == v->ins && sent[i].gain == v->gain &&
                            sent[i].step == v->step)))
            continue;
        send(PKT_VOICE, (u8)i, (u16)((u16)v->ins << 8 | v->gain),
             (u16)((u16)flags << 8 | ((v->step >> 16) & 0xFF)),
             (u16)v->step, v->offset);
        sent[i].valid = 1;
        sent[i].active = v->active;
        sent[i].ins = v->ins;
        sent[i].gain = v->gain;
        sent[i].step = v->step;
    }

    u16 n = tick_samples();
    send(PKT_TICK, 0, n, np_ord, (u16)(np_row << 8 | (np_zplus & 0xFF)),
         (u16)((np_zinfo & 0xFF) << 8 | (player_playing() ? 1 : 0)));
    produced++;

    for (int i = 0; i < 8; i++)
        voice_advance(&mix_voices[i], n);
}
