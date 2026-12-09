/*
 * PC reference render of the sound path, for checking the console output.
 *
 *   cc -O2 -Imd -Icommon tools/host_render.c -o build/host_render
 *   build/host_render build/data.bin seconds out.wav [start order [entry]]
 * entry: data directory index of the song (0 MUSIC0, 5 MUSIC1). With a
 * start order, speed / tempo are carried from order 0 (zcarrystate) as
 * for a demo started at a part.
 *
 * Runs the real 68000 player and packet code (md/player.c, md/sound.c, built
 * for the PC) and feeds the packets to a mixer written the same way as
 * sh/mixer.c (same integer steps, same tick records). Output: 16-bit stereo
 * WAV at the PWM rate (PWM_CLOCK / PWM_PERIOD = 22041.53 Hz, written as
 * 22042), PWM value - centre scaled by 64.
 *
 * The SRM is big-endian in ROM; the PC copy is converted to host order first.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static volatile uint16_t host_comm[8];
static uint16_t host_intctl;
static volatile uint16_t *host_comm_ref(int ofs);
#define COMM(ofs)   (*host_comm_ref(ofs))
#define MARS_INTCTL host_intctl
#define SH2_RESET_CHECK() ((void)0)
#define SLAVE_STAGE_SHOW(s) ((void)(s))

#include "../md/player.c"
#include "../md/sound.c"

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static uint16_t be16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }

/* ---- mixer, as sh/mixer.c ---- */
typedef struct { uint16_t hdr, w[4]; } packet;
static packet *pk;
static size_t npk, cap;
static uint16_t consumed_ticks;

typedef struct {
    const int8_t *data;
    uint32_t pos, step, end, loop_pos;
    uint8_t ins, gain, loop, active, ended, right;
} voice;
static voice vc[8];
static uint8_t *song;   /* host-order copy */

static void set_instrument(voice *v, uint8_t ins)
{
    v->ins = ins;
    v->data = 0;
    if (!ins)
        return;
    const ModHeader *h = (const ModHeader *)song;
    const ModInstrument *ip = (const ModInstrument *)(song + h->instruments_off) + (ins - 1);
    if (!ip->length)
        return;
    v->loop = (ip->flags & 1) && ip->loop_end > ip->loop_start;
    v->end = (v->loop ? ip->loop_end : ip->length) << 16;
    v->loop_pos = ip->loop_start << 16;
    v->data = (const int8_t *)(song + ip->data_offset);
}

static uint32_t apply(const packet *p)
{
    uint8_t type = (p->hdr >> 4) & 15;
    if (type == PKT_START) {
        for (int i = 0; i < 8; i++) {
            memset(&vc[i], 0, sizeof vc[i]);
            vc[i].right = (p->w[2] >> i) & 1;
        }
    } else if (type == PKT_VOICE) {
        voice *v = &vc[p->hdr & 7];
        uint8_t ins = p->w[0] >> 8, flags = p->w[1] >> 8;
        if (ins != v->ins)
            set_instrument(v, ins);
        v->gain = (uint8_t)p->w[0];
        v->step = (uint32_t)(p->w[1] & 0xFF) << 16 | p->w[2];
        v->active = (flags & VF_ACTIVE) != 0;
        if (flags & VF_TRIGGER) {
            v->ended = 0;
            v->pos = (uint32_t)p->w[3] << 16;
        } else if (flags & VF_SETPOS) {
            v->pos = (uint32_t)p->w[3] << 16;
        }
    } else if (type == PKT_TICK) {
        return p->w[0];
    }
    return 0;
}

/* listening checks (not the console's mixing): HR_SOLO=n renders
 * instrument n only; HR_INTERP=1 interpolates linearly between a sample and
 * the next one in play order (across the loop seam) */
static int solo, interp;

static void mix(int32_t *acc, voice *v, uint32_t n)
{
    uint32_t pos = v->pos;
    if (solo && v->ins != solo)
        n = 0;
    for (uint32_t i = 0; i < n; i++) {
        int32_t smp = v->data[pos >> 16];
        if (interp) {
            uint32_t nx = (pos >> 16) + 1;
            if (v->loop && nx << 16 >= v->end)
                nx = v->loop_pos >> 16;
            int32_t b = nx << 16 < v->end ? v->data[nx] : 0;
            smp = (smp * (int32_t)(65536 - (pos & 0xFFFF)) + b * (int32_t)(pos & 0xFFFF)) >> 16;
        }
        acc[2 * i + v->right] += smp * (int32_t)v->gain;
        pos += v->step;
        if (pos >= v->end) {
            if (v->loop) {
                do                      /* as sh/mixer.c */
                    pos -= v->end - v->loop_pos;
                while (pos >= v->end);
            } else {
                v->ended = 1;
                pos = 0;
                break;
            }
        }
    }
    v->pos = pos;
}

/* ---- stand-in for the slave's COMM side ---- */
static volatile uint16_t *host_comm_ref(int ofs)
{
    if (host_intctl) {          /* a packet was raised: take it, ack it */
        host_intctl = 0;
        if (npk == cap) {
            cap = cap ? cap * 2 : 4096;
            pk = realloc(pk, cap * sizeof *pk);
        }
        packet *p = &pk[npk++];
        p->hdr = host_comm[COMM_OFS_HEADER / 2];
        for (int i = 0; i < 4; i++)
            p->w[i] = host_comm[COMM_OFS_PAYLOAD / 2 + i];
        if (((p->hdr >> 4) & 15) == PKT_TICK)
            host_comm[COMM_OFS_CONSUMED / 2] = ++consumed_ticks;   /* never full */
        host_comm[COMM_OFS_ACK / 2] = SND_READY | (p->hdr >> 8);
    }
    return &host_comm[ofs / 2];
}

static void put32(FILE *f, uint32_t v) { fwrite(&v, 4, 1, f); }
static void put16(FILE *f, uint16_t v) { fwrite(&v, 2, 1, f); }

int main(int argc, char **argv)
{
    if (argc < 4) {
        fprintf(stderr, "usage: host_render data.bin seconds out.wav\n");
        return 1;
    }
    FILE *f = fopen(argv[1], "rb");
    static uint8_t data[4 << 20];
    size_t len = fread(data, 1, sizeof data, f);
    fclose(f);
    (void)len;
    const uint8_t *de = data + 8 + 12 * (argc > 5 ? atoi(argv[5]) : 0);
    uint32_t rom_ofs = be32(de);
    uint32_t size = be32(de + 4);
    uint8_t pan = de[8];
    song = malloc(size);
    memcpy(song, data + rom_ofs - DATA_BASE, size);

    /* to host byte order: header, instruments, pattern table */
    ModHeader *h = (ModHeader *)song;
    const uint8_t *b = data + rom_ofs - DATA_BASE;
    h->magic = be32(b);
    h->num_orders = be16(b + 4);
    h->num_instruments = be16(b + 6);
    h->num_patterns = be16(b + 8);
    h->pad = 0;
    h->order_list_off = be32(b + 16);
    h->instruments_off = be32(b + 20);
    h->patterns_tbl_off = be32(b + 24);
    h->samples_off = be32(b + 28);
    for (int i = 0; i < h->num_instruments; i++) {
        const uint8_t *q = b + h->instruments_off + 48 * i;
        ModInstrument *ip = (ModInstrument *)(song + h->instruments_off) + i;
        ip->c2spd = be16(q + 30);
        ip->length = be32(q + 32);
        ip->loop_start = be32(q + 36);
        ip->loop_end = be32(q + 40);
        ip->data_offset = be32(q + 44);
    }
    for (int i = 0; i < h->num_patterns; i++)
        ((uint32_t *)(song + h->patterns_tbl_off))[i] = be32(b + h->patterns_tbl_off + 4 * i);

    solo = getenv("HR_SOLO") ? atoi(getenv("HR_SOLO")) : 0;
    interp = getenv("HR_INTERP") ? atoi(getenv("HR_INTERP")) : 0;
    host_comm[COMM_OFS_ACK / 2] = SND_READY;
    if (!zinitmodule(song)) {
        fprintf(stderr, "bad module\n");
        return 1;
    }
    sound_wait_ready();
    zplaysong(argc > 4 ? atoi(argv[4]) : 0);   /* optional start order */
    if (argc > 4) {                            /* as a demo started at a part */
        zcarrystate(atoi(argv[4]));
        fprintf(stderr, "start order %d: speed %d tempo %d\n", atoi(argv[4]), np_speed, np_tempo);
    }
    sound_start_song(rom_ofs, pan);

    uint32_t total = (uint32_t)(atof(argv[2]) * PWM_CLOCK / PWM_PERIOD);
    int16_t *out = calloc(total, 4);
    int32_t *acc = calloc(2 * 4096, 4);
    uint32_t done = 0;
    size_t next = 0;
    while (done < total) {
        sound_tick();
        uint32_t n = 0;
        while (next < npk && !(n = apply(&pk[next++])))
            ;
        if (n > total - done)
            n = total - done;
        memset(acc, 0, 2 * n * 4);
        for (int i = 0; i < 8; i++)
            if (vc[i].active && !vc[i].ended && vc[i].data)
                mix(acc, &vc[i], n);
        for (uint32_t i = 0; i < 2 * n; i++)
            out[2 * done + i] = (int16_t)((acc[i] >> 7) * 64);
        done += n;
    }

    f = fopen(argv[3], "wb");
    fwrite("RIFF", 1, 4, f); put32(f, 36 + total * 4);
    fwrite("WAVEfmt ", 1, 8, f); put32(f, 16); put16(f, 1); put16(f, 2);
    put32(f, 22042); put32(f, 22042 * 4); put16(f, 4); put16(f, 16);
    fwrite("data", 1, 4, f); put32(f, total * 4);
    fwrite(out, 4, total, f);
    fclose(f);
    printf("%s: %u samples, %zu packets, %u ticks\n", argv[3], total, npk, consumed_ticks);
    return 0;
}
