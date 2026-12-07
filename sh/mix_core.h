/*
 * The mixer's per-voice arithmetic (sh/mixer.c), in a header so that a
 * host test can run it against the per-sample version. Included by
 * sh/mixer.c only (static functions).
 *
 * Every sample: acc += sample (s8) * gain (0..128), pos += step (16.16),
 * then the loop / end test (mix_voice). mix_seg gives the same sums with
 * fewer steps: a voice whose n samples cannot reach its end (n * step <
 * end - pos, tested with a bound that never says "cannot" wrongly) needs
 * no test inside them, and two such voices are mixed in one pass; the
 * first voices of a side store their sum instead of adding to the
 * accumulator, so the accumulator needs no clearing. Voices that may reach
 * their end in the n samples use mix_voice as before.
 */
#ifndef MIX_CORE_H
#define MIX_CORE_H

typedef struct {
    const s8 *data;
    u32 pos, step;
    u32 end;            /* (loop ? loop_end : length) << 16 */
    u32 loop_pos;       /* loop_start << 16 */
    u8 ins, gain, loop, active, ended, right;
} voice;

/* Voices whose step is at least this read their samples through the
 * cache-through ROM alias (sh/mixer.c rom_bench) */
static u32 ct_step = ~0u;

static const s8 *voice_data(const voice *v)
{
    return v->step >= ct_step ? (const s8 *)CACHE_THROUGH(v->data) : v->data;
}

static void mix_voice(voice *v, s32 *out, u32 n)
{
    u32 pos = v->pos, step = v->step, end = v->end;
    const s8 *d = voice_data(v);
    s32 g = v->gain;
    for (u32 i = 0; i < n; i++) {
        out[i] += d[pos >> 16] * g;
        pos += step;
        if (pos >= end) {
            if (v->loop) {
                /* keep what went past the end (C++ Music/st3play.cpp:
                 * 2109-2113 WRAP_LOOP, realPos -= looplen, the fraction
                 * kept); the A1200 mixer restarted at loop_start, which
                 * shifts the wave at each wrap (2026-12-06 hardware: the
                 * strings crackled) */
                do
                    pos -= end - v->loop_pos;
                while (pos >= end);
            } else {
                v->ended = 1;
                pos = 0;
                break;
            }
        }
    }
    v->pos = pos;
}

/* n samples of v without the end test (the caller checked); add: to out,
 * else store */
static __attribute__((noinline)) void mix1(s32 *o, voice *v, u32 n, int add)
{
    const s8 *d = voice_data(v);
    u32 p = v->pos, s = v->step;
    s32 g = v->gain;
    if (add) {
        do {
            *o += d[p >> 16] * g;
            o++;
            p += s;
        } while (--n);
    } else {
        do {
            *o++ = d[p >> 16] * g;
            p += s;
        } while (--n);
    }
    v->pos = p;
}

typedef struct {
    const s8 *da, *db;
    u32 pa, sa, pb, sb;
    s32 ga, gb;
} mix2_args;
#ifdef MIX2_ASM
void mix2_asm(s32 *o, mix2_args *a, u32 n, u32 add);    /* sh/mix2.S */
static u8 mix2_asm_ok;                  /* sh/mixer.c mix2_check */
#endif

static __attribute__((noinline)) void mix2_c(s32 *o, voice *a, voice *b, u32 n, int add)
{
    const s8 *da = voice_data(a), *db = voice_data(b);
    u32 pa = a->pos, sa = a->step, pb = b->pos, sb = b->step;
    s32 ga = a->gain, gb = b->gain;
    if (add) {
        do {
            *o += da[pa >> 16] * ga + db[pb >> 16] * gb;
            o++;
            pa += sa;
            pb += sb;
        } while (--n);
    } else {
        do {
            *o++ = da[pa >> 16] * ga + db[pb >> 16] * gb;
            pa += sa;
            pb += sb;
        } while (--n);
    }
    a->pos = pa;
    b->pos = pb;
}

static void mix2(s32 *o, voice *a, voice *b, u32 n, int add)
{
#ifdef MIX2_ASM
    if (mix2_asm_ok) {
        mix2_args m = { voice_data(a), voice_data(b), a->pos, a->step,
                        b->pos, b->step, a->gain, b->gain };
        mix2_asm(o, &m, n, (u32)add);
        a->pos = m.pa;
        b->pos = m.pb;
        return;
    }
#endif
    mix2_c(o, a, b, n, add);
}

/* samples at .. at + n - 1 (n >= 1, at + n <= the rows' length) of both
 * sides: acc[side][..] = the sum of the side's playing voices; *mixed |=
 * the bits of the voices mixed */
static void mix_seg(voice *vc, s32 *acc0, s32 *acc1, u32 at, u32 n, u32 *mixed)
{
    for (u32 side = 0; side < 2; side++) {
        s32 *o = (side ? acc1 : acc0) + at;
        voice *f[8], *sl[8];
        u32 nf = 0, ns = 0, bit = 1;
        for (int i = 0; i < 8; i++, bit <<= 1) {
            voice *v = &vc[i];
            if (v->right != side || !v->active || v->ended || !v->data)
                continue;
            *mixed |= bit;
            /* n * step < end - pos, by n * 256 * ((step >> 8) + 1) <=
             * ((end - pos) >> 8) * 256 (no overflow: step < 2^24, n <= 368) */
            if (v->pos < v->end &&
                n * ((v->step >> 8) + 1) <= ((v->end - v->pos) >> 8))
                f[nf++] = v;
            else
                sl[ns++] = v;
        }
        int add = 0;
        u32 k = 0;
        for (; k + 1 < nf; k += 2) {
            mix2(o, f[k], f[k + 1], n, add);
            add = 1;
        }
        if (k < nf) {
            mix1(o, f[k], n, add);
            add = 1;
        }
        if (!add)
            for (u32 i = 0; i < n; i++)
                o[i] = 0;
        for (u32 j = 0; j < ns; j++)
            mix_voice(sl[j], o, n);
    }
}

#endif
