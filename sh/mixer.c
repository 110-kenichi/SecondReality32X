/*
 * Slave SH2: 8-voice S3M mixer into 32X PWM stereo (design doc option B).
 *
 * Data flow (protocol: common/sound_ipc.h, docs/sound.md):
 *   68000 player --COMM packets + CMD interrupt--> cmd_irq: ring in SDRAM
 *   dma_irq (DMA channel 1 end): start the next buffer, then mix one buffer,
 *   taking tick records from the ring.
 *
 * Feeding the PWM: SH2 DMA channel 1, PWM DREQ, one long per stereo sample
 * to the PWM left/right registers (d32xr marssound.c Mars_Sec_InitSoundDMA /
 * S_Sec_DMA1Handler). Chosen over the PWM timer interrupt because the DMA
 * moves the samples without the CPU: the CPU is needed once per buffer
 * (368 samples) instead of once per sample or per few samples, so drawing
 * on the slave is interrupted 60 times a second, not thousands. NBUF = 3
 * keeps two mixed buffers (2 frames) queued behind the one playing.
 *
 * Where the mixing runs: the DMA interrupt only starts the next buffer and
 * queues the one that ended; the slave's main loop mixes it between jobs
 * (mixer_poll_piece, in pieces: MIX_PIECE). Mixing one buffer takes
 * about 3400..3900 FRT counts
 * (2026-12-05 hardware, A on the MNTSCRL measurement screen); in the
 * interrupt it stopped the slave in the middle of a job's unit, and the
 * master waited for it (T 5869: P 2594 + the slave's V 5772, of it 3911
 * the mixer). The buffer queued at one interrupt plays after the next one
 * ends, so the main loop has one buffer time to mix it; if it has not
 * begun by the next interrupt (the slave busy all that time), the
 * interrupt mixes it, as before.
 *
 * Mixing is the A1200 mixer (audio.c mix_range) per voice and side:
 *   sample (s8) * gain (0..128), pos += step (16.16), loop / end test after
 *   each sample; a loop wraps by its length (the C++ version's st3play).
 *   md/sound.c voice_advance models exactly these steps.
 */
#include "hw.h"
#include "shared.h"
#include "frt.h"
#include "mixer.h"
#include "sound_ipc.h"

/* One buffer = 368 samples = 16.7 ms = 1.00 NTSC frame
 * (22041.53 Hz / 59.92 Hz = 367.8). */
#ifndef BUF_SAMPLES                 /* (test builds: DEFS="-DBUF_SAMPLES=184 -DNBUF=6") */
#define BUF_SAMPLES 368
#endif
#ifndef NBUF
#define NBUF        3
#endif

/* PWM sample range (d32xr marssound.c:13-15 for this cycle setting:
 * SAMPLE_MIN 2, SAMPLE_MAX 1032, SAMPLE_CENTER (MAX - MIN) / 2 = 515).
 * Four voices per side at full scale: 4 * 128 * 128 = 65536, >> 7 = 512,
 * so 515 +- 512 stays inside 2..1032 without clipping. */
#define PWM_MIN     2
#define PWM_MAX     1032
#define PWM_CENTER  515
#define MIX_SHIFT   7

#define ROM_SH2     0x02000000UL    /* cached ROM; read only, so no coherency issue */

typedef struct {
    u16 hdr;
    u16 w[4];
} packet;

#define RING_SIZE   256             /* (QUEUE_TICKS + 2) * 9 packets fit easily */
static packet ring[RING_SIZE];
static volatile u32 ring_head;      /* written by cmd_irq only */
static volatile u32 ring_tail;      /* written by the mixer only */
static u8 last_seq;

#define MIX2_ASM                    /* sh/mix2.S */
#include "mix_core.h"

static voice vc[8];
static u32 song;                    /* ROM offset of the SRM, 0 = none */
static u32 tick_left;               /* samples left in the current tick */
static u16 consumed;                /* tick records applied (COMM12) */
static u32 pos_now, zinfo_now, ticks_now;

static u32 buf[NBUF][BUF_SAMPLES] __attribute__((aligned(16)));
static s32 acc[2][BUF_SAMPLES];
static u32 buf_pos[NBUF], buf_zinfo[NBUF], buf_ticks[NBUF];
static u32 playing_buf;
/* (ct_step, in mix_core.h: set by rom_bench() from timings taken on this
 * machine at start-up; ~0 = always cached) */
static volatile u32 cmd_count;      /* CMD interrupts taken (for the MAX line) */
volatile u32 mixer_ticks_sum;
static volatile u32 n_queued;       /* buffers ended (the DMA interrupt) */
static volatile u32 n_mixed;        /* of them mixed again */
static u32 next_mix;                /* the oldest buffer not mixed yet */
static volatile u8 mixing;          /* mixer_poll_piece is mixing (or checking) */
static u32 mixed_voices;            /* bit i: voice i was mixed in the buffer */
#ifdef SND_DIAG
static volatile u8 buf_ready[NBUF]; /* mixed since the DMA last began it */
#endif

static u32 rd32(u32 rom_ofs)
{
    return *(const u32 *)(ROM_SH2 + rom_ofs);
}

/* instrument header: SRM ModInstrument (48 bytes, A1200 mod.h) */
static void set_instrument(voice *v, u8 ins)
{
    v->ins = ins;
    v->data = 0;
    if (!song || !ins)
        return;
    u32 hdr = song + rd32(song + 20) + 48u * (ins - 1);   /* instruments_off */
    u8 flags = *(const u8 *)(ROM_SH2 + hdr + 29);
    u32 length = rd32(hdr + 32), ls = rd32(hdr + 36), le = rd32(hdr + 40);
    if (!length)
        return;
    /* A1200 player.c update_voice: loop = (flags & 1) && loop_end > loop_start */
    v->loop = (flags & 1) && le > ls;
    v->end = (v->loop ? le : length) << 16;
    v->loop_pos = ls << 16;
    v->data = (const s8 *)(ROM_SH2 + song + rd32(hdr + 44));
}

static void apply(const packet *p)
{
    u8 type = (p->hdr >> 4) & 0x0F;
    if (type == PKT_START) {
        song = (u32)p->w[0] << 16 | p->w[1];
        for (int i = 0; i < 8; i++) {
            vc[i].active = 0;
            vc[i].ended = 0;
            vc[i].right = (p->w[2] >> i) & 1;
            set_instrument(&vc[i], 0);
        }
        tick_left = 0;
    } else if (type == PKT_VOICE) {
        voice *v = &vc[p->hdr & 7];
        u8 ins = p->w[0] >> 8, flags = p->w[1] >> 8;
        /* A1200 update_voice may change the instrument without restarting:
         * the position carries on in the new sample */
        if (ins != v->ins)
            set_instrument(v, ins);
        v->gain = (u8)p->w[0];
        v->step = (u32)(p->w[1] & 0xFF) << 16 | p->w[2];
        v->active = (flags & VF_ACTIVE) != 0;
        if (flags & VF_TRIGGER) {
            v->ended = 0;
            v->pos = (u32)p->w[3] << 16;
        } else if (flags & VF_SETPOS) {
            v->pos = (u32)p->w[3] << 16;    /* "ended" stays (A1200 player.c) */
        }
    } else if (type == PKT_TICK) {
        tick_left = p->w[0];
        pos_now = (u32)p->w[1] << 16 | p->w[2];
        zinfo_now = p->w[3];
        if (p->w[3] & 1)
            ticks_now++;
        consumed++;
        MARS_COMM(COMM_OFS_CONSUMED) = consumed;
    }
}

/* Apply packets up to and including the next PKT_TICK. 0 = ran out first. */
static int next_tick(void)
{
    while (ring_tail != ring_head) {
        const packet *p = &ring[ring_tail & (RING_SIZE - 1)];
        ring_tail++;
        apply(p);
        if (((p->hdr >> 4) & 0x0F) == PKT_TICK)
            return 1;
    }
    return 0;
}

/* A buffer is mixed in pieces of MIX_PIECE samples (about 600 FRT counts
 * of the 3400..3900 a buffer takes), so a job the master posts while the
 * slave mixes waits at most one piece (sh/slave.c does jobs first).
 * 2026-12-05 hardware, RAYSCRL where the sword's hilt is largest: the
 * slave began its share of a scr about 4100 counts late (P 5877, V 1756),
 * as it was mixing a whole buffer. State of the buffer being mixed: */
#define MIX_PIECE   64
static u32 mix_b, mix_done, mix_c0, mix_dt;
static u8 mix_open;

static void mix_begin(u32 b)
{
    buf_pos[b] = pos_now;
    buf_zinfo[b] = zinfo_now;
    buf_ticks[b] = ticks_now;
    mixed_voices = 0;

    mix_b = b;
    mix_done = 0;
    mix_c0 = cmd_count;
    mix_open = 1;
}

/* samples mix_done .. lim of the open buffer */
static void mix_upto(u32 lim)
{
    volatile shared_block *sh = SHARED;
    while (mix_done < lim) {
        u32 n = lim - mix_done;
        if (!tick_left && !next_tick()) {
            if (song)
                sh->s_underruns++;          /* no record: keep the voices going */
        } else if (tick_left < n) {
            n = tick_left;
        }
        if (n)
            mix_seg(vc, acc[0], acc[1], mix_done, n, &mixed_voices);
#ifdef SND_DIAG
        /* the bytes the playing voices read next, through both aliases */
        for (int i = 0; i < 8; i++) {
            voice *v = &vc[i];
            if (!v->active || v->ended || !v->data)
                continue;
            const s8 *c = v->data + (v->pos >> 16);
            const volatile s8 *t = (const volatile s8 *)CACHE_THROUGH(c);
            for (int k = 0; k < 4; k++)
                if (c[k] != t[k])
                    sh->s_ct_bad++;
        }
#endif
        mix_done += n;
        if (tick_left)
            tick_left -= n;
    }
}

static void mix_end(void)
{
    u32 *out = buf[mix_b];
    for (u32 i = 0; i < BUF_SAMPLES; i++) {
        u32 l = (u32)(PWM_CENTER + (acc[0][i] >> MIX_SHIFT));
        u32 r = (u32)(PWM_CENTER + (acc[1][i] >> MIX_SHIFT));
        out[i] = l << 16 | r;
    }
#ifdef SND_DIAG
    buf_ready[mix_b] = 1;
#endif
    mix_open = 0;
}

static void dma_start(u32 b)
{
    SH2_DMA_SAR1 = (u32)CACHE_THROUGH(buf[b]);
    SH2_DMA_TCR1 = BUF_SAMPLES;             /* longs */
    /* dest fixed, src increment, long, external request (PWM DREQ), DACK,
     * interrupt at the end, enable (d32xr marssound.c:1211) */
    SH2_DMA_CHCR1 = 0x18E5;
}

/* one piece of the oldest queued buffer (it plays after the other two);
 * 1 when that finished the buffer */
static int mix_piece(void)
{
    volatile shared_block *sh = SHARED;
    u16 t0 = frt_read();
    if (!mix_open)
        mix_begin(next_mix);
    u32 lim = mix_done + MIX_PIECE;
    if (lim > BUF_SAMPLES)
        lim = BUF_SAMPLES;
    mix_upto(lim);
    int fin = mix_done == BUF_SAMPLES;
    if (fin)
        mix_end();
    mix_dt += (u16)(frt_read() - t0);
    if (!fin)
        return 0;
    u32 dt = mix_dt;
    mix_dt = 0;
    sh->s_mix_ticks = dt;
    mixer_ticks_sum += dt;

    if (dt > sh->s_mix_max) {               /* where the worst buffer was */
        sh->s_mix_max = dt;
        sh->s_max_buffer = sh->s_mix_buffers;
        sh->s_max_pos = buf_pos[mix_b];
        sh->s_max_cmds = cmd_count - mix_c0;
        u32 nv = 0;
        for (u32 m = mixed_voices; m; m >>= 1)
            nv += m & 1;
        sh->s_max_voices = nv;
    }
    sh->s_mix_buffers++;
    next_mix = mix_b + 1 == NBUF ? 0 : mix_b + 1;
    n_mixed++;
    return 1;
}

/* the rest of the oldest queued buffer */
static void mix_next(void)
{
    while (!mix_piece())
        ;
}

/* DMA channel 1 transfer end (sh/start.s slav_irq level 4) */
void mixer_dma_irq(void)
{
    volatile shared_block *sh = SHARED;
#ifdef SND_DIAG
    /* the DMA ended with the FIFO filled; empty now = the interrupt came
     * so late that the PWM ran out of samples */
    int empty = (MARS_PWM_LEFT & 0x4000) != 0;
#endif

    (void)SH2_DMA_CHCR1;                    /* read TE, then clear it */
    SH2_DMA_CHCR1 = 0;                      /* (d32xr marshw.c:1130) */

    playing_buf = (playing_buf + 1) % NBUF;
#ifdef SND_DIAG
    /* 2026-12-09 hardware recordings: at some buffer starts (every 2.5
     * buffers on average, with 368 and with 736) the output jumps ahead
     * by about 2.5 samples (1.5..3.3), i.e. samples are lost: up to the
     * FIFO's 3. K counts the restarts that find the left FIFO full. */
    if (MARS_PWM_LEFT & 0x8000)
        sh->s_full_restart++;
#endif
    /* Start the next buffer only when the FIFO has room (at most about
     * 200 FRT counts = 6 samples). Restarted on a full FIFO, the output
     * lost samples at some buffer starts: 2026-12-09 hardware recordings,
     * clicks at 2 / 3 frame spacing (4 / 6 with 736-sample buffers), the
     * wave jumping ahead by about 2.5 samples there, none in the PC mix;
     * with this wait (then the PWM_WAIT test build) the user heard no
     * clicks. */
    {
        u16 w0 = frt_read();
        while ((MARS_PWM_LEFT & 0x8000) && (u16)(frt_read() - w0) < 200)
            ;
    }
    dma_start(playing_buf);

    /* as heard: the position at the start of the buffer now playing */
    sh->s_ord_row = buf_pos[playing_buf];
    sh->s_zinfo = buf_zinfo[playing_buf];
    sh->s_tick_count = buf_ticks[playing_buf];
#ifdef SND_DIAG
    if (empty || !buf_ready[playing_buf]) {
        if (empty)
            sh->s_fifo_empty++;
        if (!buf_ready[playing_buf])
            sh->s_stale++;
        sh->s_ev_pos = buf_pos[playing_buf];
    }
    buf_ready[playing_buf] = 0;
#endif

    if (n_queued != n_mixed && !mixing) {   /* the main loop missed it */
        mix_next();
        sh->s_mix_late++;
    }
    n_queued++;
}

int mixer_pending(void)
{
    return n_queued != n_mixed;
}

/* slave main loop (between jobs) and sh/split.h (between units): one
 * piece; 0 if nothing was queued */
int mixer_poll_piece(void)
{
    if (n_queued == n_mixed)
        return 0;
    mixing = 1;                             /* first: the interrupt then
                                             * leaves the buffer to us */
    if (n_queued != n_mixed)
        mix_piece();
    mixing = 0;
    return 1;
}

/* CMD interrupt from the 68000: take one packet (sh/start.s slav_irq level 8,
 * the interrupt is cleared there before this runs) */
void mixer_cmd_irq(void)
{
    u16 hdr = MARS_COMM(COMM_OFS_HEADER);
    cmd_count++;
    u8 seq = hdr >> 8;
    if (seq != last_seq) {
        u32 h = ring_head;
        if (h - ring_tail < RING_SIZE) {
            packet *p = &ring[h & (RING_SIZE - 1)];
            p->hdr = hdr;
            for (int i = 0; i < 4; i++)
                p->w[i] = MARS_COMM(COMM_OFS_PAYLOAD + 2 * i);
            ring_head = h + 1;
        }
        last_seq = seq;
    }
    MARS_COMM(COMM_OFS_ACK) = SND_READY | seq;
}

/* Time one buffer of one voice read from ROM, cached and cache-through,
 * at the steps in bench_step (1, 2, 4 and 10 bytes per sample; 10 is about
 * the largest step MUSIC0 uses: 0xA2644 at order 72 row 0, from
 * tools/host_render.c). The cache is purged before each run, as after the
 * slave has been drawing. Shown on the measurement screen. */
#define SH2_CCR (*(volatile u8 *)0xFFFFFE92)   /* sh/start.s CacheControl */
static const u32 bench_step[BENCH_STEPS] = { 0x10000, 0x20000, 0x40000, 0xA0000 };

static void rom_bench(void)
{
    volatile shared_block *sh = SHARED;
    voice v = { 0 };
    v.gain = 64;
    v.end = 0xFFFF0000u;                    /* no end inside one buffer */
    v.loop = 0;
    for (u32 i = 0; i < BENCH_STEPS; i++) {
        u32 t[2];
        for (u32 through = 0; through < 2; through++) {
            v.pos = 0;
            v.step = bench_step[i];
            v.data = (const s8 *)(ROM_SH2 + DATA_BASE);
            ct_step = through ? 0 : ~0u;
            SH2_CCR = 0x11;                 /* purge, cache on */
            u16 t0 = frt_read();
            mix_voice(&v, acc[0], BUF_SAMPLES);
            t[through] = (u16)(frt_read() - t0);
        }
        sh->s_bench_cached[i] = t[0];
        sh->s_bench_through[i] = t[1];
    }
    /* The cached time grows with the step, the cache-through time does not.
     * ct_step = where the two cross, linear between the two bench steps
     * around the crossing (2026-12-05 hardware: 670 / 677 at step 4,
     * 1058 / 671 at step 10 -> 4.1; step 8, used at order 77 row 1, was
     * then still read cached). */
    ct_step = ~0u;
    for (u32 i = 0; i < BENCH_STEPS; i++) {
        s32 d1 = (s32)sh->s_bench_through[i] - (s32)sh->s_bench_cached[i];
        if (d1 >= 0)
            continue;
        if (i == 0) {
            ct_step = bench_step[0];
        } else {
            s32 d0 = (s32)sh->s_bench_through[i - 1] - (s32)sh->s_bench_cached[i - 1];
            u32 span = bench_step[i] - bench_step[i - 1];
            ct_step = bench_step[i - 1] + (u32)((span >> 8) * (u32)d0 / (u32)(d0 - d1)) * 256u;
        }
        break;
    }
#ifdef CT_OFF
    ct_step = ~0u;                          /* test: every voice cached */
#endif
    sh->s_ct_step = ct_step;
}

/* mix2_asm against mix2_c on ROM bytes (cached), store and add, several
 * lengths, steps, positions and gains; any difference: the C is used */
static void mix2_check(void)
{
    static s32 o1[64], o2[64];
    u32 bad = 0;
    for (u32 t = 0; t < 64; t++) {
        voice a = { 0 }, b = { 0 }, c, d;
        a.data = (const s8 *)(ROM_SH2 + DATA_BASE + t * 997);
        b.data = (const s8 *)(ROM_SH2 + DATA_BASE + 50000 + t * 331);
        a.pos = t * 0x12345;
        a.step = 0x100 + t * 0x3F71;
        a.gain = (u8)(t * 2);
        b.pos = t * 0x2C3D1;
        b.step = 0x20000 + t * 0x1F05;
        b.gain = (u8)(128 - t);
        a.end = b.end = ~0u;
        c = a;
        d = b;
        u32 n = 1 + (t * 7 & 63), add = t & 1;
        for (u32 i = 0; i < 64; i++)
            o1[i] = o2[i] = (s32)(i * 0x1357 - 40000);
        mix2_c(o1, &a, &b, n, (int)add);
        mix2_args m = { c.data, d.data, c.pos, c.step, d.pos, d.step, c.gain, d.gain };
        mix2_asm(o2, &m, n, add);
        if (m.pa != a.pos || m.pb != b.pos)
            bad++;
        for (u32 i = 0; i < 64; i++)
            if (o1[i] != o2[i])
                bad++;
    }
    mix2_asm_ok = bad == 0;
    SHARED->s_mix2_bad = bad;
}

void mixer_init(void)
{
    /* DMA channel 1 and its interrupt (d32xr marssound.c:1462-1467,
     * marsnew.c:350-354: VCR1 = 66 is the vector of the "level 4 & 5"
     * slot, IPRA DMAC priority 4) */
    MARS_COMM(COMM_OFS_CONSUMED) = SLAVE_STAGE_INIT;
    (void)SH2_DMA_CHCR1;        /* stop channel 1 first; TE clears when 0 is */
    SH2_DMA_CHCR1 = 0;          /* written after reading 1 (marshw.c:1130) */
    (void)SH2_DMA_DMAOR;        /* AE / NMIF the same way */
    SH2_DMA_SAR1 = 0;
    SH2_DMA_DAR1 = MARS_PWM_STEREO_ADDR;
    SH2_DMA_TCR1 = 0;
    SH2_DMA_DRCR1 = 0;
    SH2_DMA_DMAOR = 1;
    SH2_DMA_VCR1 = 66;
    SH2_INT_IPRA = (SH2_INT_IPRA & 0xF0FF) | 0x0400;

    rom_bench();
    mix2_check();

    MARS_COMM(COMM_OFS_CONSUMED) = SLAVE_STAGE_PWM;
    /* PWM (d32xr marshw.c:318-345 Mars_InitPWM) */
    MARS_PWM_MONO = 1;
    MARS_PWM_MONO = 1;
    MARS_PWM_MONO = 1;
    MARS_PWM_CYCLE = PWM_CYCLE_REG;
    MARS_PWM_CTRL = 0x0185;     /* TM = 1, RTP (DREQ), right -> R, left -> L */
    /* ramp from the minimum to the centre to avoid a click on real hardware
     * (same loop as Mars_InitPWM: about 2 s) */
    for (u32 s = PWM_MIN; s < PWM_CENTER; s++) {
        for (u32 k = 0; k < (22050u * 2) / (PWM_CENTER - PWM_MIN); k++) {
            while (MARS_PWM_MONO & 0x8000) ;
            MARS_PWM_MONO = (u16)s;
        }
    }

    MARS_COMM(COMM_OFS_CONSUMED) = SLAVE_STAGE_DMA;
    for (u32 b = 0; b < NBUF; b++) {
        mix_begin(b);                       /* silence until the first song */
        mix_upto(BUF_SAMPLES);
        mix_end();
    }
    playing_buf = 0;
    dma_start(0);
#ifdef SND_DIAG
    buf_ready[0] = 0;
#endif

    MARS_COMM(COMM_OFS_CONSUMED) = 0;
    MARS_INTMASK_LO = MARS_INT_CMD;
    MARS_COMM(COMM_OFS_ACK) = SND_READY;    /* seq 0: the 68000 may send */
}
