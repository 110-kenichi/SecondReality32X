/*
 * PAM: the explosion animation, white flash in and out.
 * Original: reference/SecondReality/PAM/OUTTAA.C (PAM.EXE, PAM.PRJ) with
 * ASMYT.ASM ulosta_frame, COPPER.ASM (palette at the retrace), TWEAK.ASM
 * tw_opengraph; data OUT.ANI (= OUT.IN0..4, INCLUDE.ASM memblock, packed
 * by ANIM.C) and PAL.PAL (= PAL.INC). C++ version: Parts/PAM/OUTTAA.cpp
 * ("C++:"). 320x200 (tw_opengraph: mode 13h, chain 4 off, CRTC byte mode).
 *
 * OUTTAA.C, step by step:
 *   :36-37  pal[a*768+b] = (63*a + (64-a)*pal[b]) / 64, a = 1..63: level 0
 *           is the picture's palette, 63 nearly white ((3969+p)/64: 62 or
 *           63; both 31 in the 32X's 5 bits)
 *   :39     wait while dis_sync() < 10 (DIS/DISINT.ASM:428-463 sync_10: 10
 *           once order:row is past 0D00h)
 *   :40-42  DAC = level 63; tw_opengraph clears both pages to colour 0
 *           (TWEAK.ASM:18-42; mode 13h leaves the overscan at colour 0)
 *   :44-61  frame_count = 0; f = 1..45: wait 4 retraces (70 Hz,
 *           COPPER.ASM:60-80 counts them); f <= 40: ulosta_frame into the
 *           other page (0A000h / 0A400h) and show it; DAC = level
 *           wfade[f] at the next retrace (copper2)
 * The part ends after f = 45 (4 * 45 = 180 frames after the sync).
 *
 * OUT.ANI (ANIM.C:20-61 packframe, ASMYT.ASM:27-190): per frame signed
 * bytes, n > 0 then a colour: n pixels of it; n < 0: skip -n pixels; 0:
 * end, then the next frame starts at the next 16-byte boundary. Each frame
 * is packed against the picture two frames before (ANIM.C:28-32: the
 * screen shows mpage1 while mpage2 is read), so frames go to the two
 * pages in turn, the first two against a cleared page. The 32X's two
 * frame buffers are those two pages: frame k is unpacked into the back
 * buffer, which holds frame k - 2. The C++ version unpacks every frame
 * into one buffer (C++:126-135); the original is followed (the A1200 port
 * found the same, src/m2/parts/pam.c:30-37). OUT.ANI holds 42 frames; 40
 * are shown (:50).
 *
 * Timing: f is due at 4 * f 70 Hz frames (sh/demo.c gives 70/60 per
 * VBlank, so 4 * 60/70 = 3.43 VBlanks a frame). The next frame is unpacked
 * ahead, right after the flip, so it is ready when due; the original
 * unpacked after the wait (CPU time, not counted). The flip and the
 * palette are both seen from the VBlank after the due one (the palette is
 * written in the next call, after the flip). At most one f a call
 * (catch-up cap, AGENTS.md).
 *
 * Byte writes of 0 to the frame buffer are ignored (AGENTS.md): single
 * bytes of colour 0 are written as ZERO_IDX, a colour no frame uses
 * (frames 0..39 use 248 colours; 42, 130, 139, 140, 158, 174, 249, 253 are
 * free, counted 2026-12-06), with colour 0's RGB.
 * Amiga port (src/m2/parts/pam.c): unpacks into fast RAM and c2p's; it
 * shows frame 0 with wfade[0] in the first 4 frames (the original shows
 * the cleared page then); here the original is followed.
 */
#include "demo.h"
#include "video.h"
#ifdef PART_PROF
#include "frt.h"
#include "text.h"
#endif

#define DATA_PAMANI   19        /* OUT.ANI, 324625 bytes */
#define DATA_PAMPAL   20        /* PAL.PAL, 768 bytes 0..63 */
#define ZERO_IDX      42        /* free colour, see above */
#define PAM_FRAMES    40        /* OUTTAA.C:50 f <= 40 */
#define PAM_STEPS     45        /* OUTTAA.C:45 f++ < 45 */
#define PAM_WAIT      4         /* OUTTAA.C:47 frame_count < 4 */

/* OUTTAA.C:21-25 (C++ OUTTAA_Data.cpp:10832-10833 the same) */
static const u8 wfade[PAM_STEPS + 1] = {
    63, 32, 16, 8, 4, 2, 1, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    1, 2, 4, 6, 9, 14, 20, 28, 37, 46,
    56, 63, 63, 63, 63, 63
};

static const u8 *ani, *ani_start, *pal0;
static u32 f70, f, next_dec;    /* f as OUTTAA.C; next_dec: frames unpacked */
static int phase, flip_pending, pal_pending, ready;
#ifdef PART_PROF
static u16 t_dec, t_dec_max, n_late;
#endif

/* DAC = level a (OUTTAA.C:36-37) */
static void set_level(u32 a)
{
    for (int b = 0; b < 768; b++)
        demo_dac[b] = (u8)((63 * a + (64 - a) * pal0[b]) / 64);
    for (int i = 0; i < 3; i++)             /* ZERO_IDX shows colour 0 */
        demo_dac[ZERO_IDX * 3 + i] = demo_dac[i];
    demo_dac_upload();
#ifdef PART_PROF
    {   /* overlay colours 1, 2 readable (measurement build only) */
        static const u16 tp[2] = { COLOR(31, 0, 0), COLOR(0, 0, 8) };
        video_set_palette(tp, 1, 2);
    }
#endif
}

/* n pixels of colour c from byte offset o of the image */
static void run(u32 o, u32 n, u32 c)
{
    volatile u8 *p = IMG_LINE(0) + o;
    u32 cb = c ? c : ZERO_IDX;
    while (n && ((u32)p & 3)) {
        *p++ = (u8)cb;
        n--;
    }
    u32 w = c * 0x01010101u;
    while (n >= 4) {
        *(volatile u32 *)p = w;
        p += 4;
        n -= 4;
    }
    while (n--)
        *p++ = (u8)cb;
}

/* ASMYT.ASM ulosta_frame: the next frame into the back buffer */
static void unpack(void)
{
    const u8 *s = ani;
    u32 o = 0;
    for (;;) {
        s8 v = (s8)*s++;
        if (v == 0)
            break;
        if (v < 0) {
            o += (u32)-v;
        } else {
            run(o, (u32)v, *s++);
            o += (u32)v;
        }
    }
    /* :193-201 the next frame at the next paragraph */
    u32 d = (u32)(s - ani_start);
    ani = ani_start + ((d + 15) & ~15u);
    next_dec++;
}

void pam_init(void)
{
    ani = ani_start = demo_data(DATA_PAMANI, 0);
    pal0 = demo_data(DATA_PAMPAL, 0);
    phase = 0;
    flip_pending = pal_pending = ready = 0;
    f = f70 = next_dec = 0;
#ifdef PART_PROF
    t_dec_max = n_late = 0;
#endif
}

int pam_frame(u32 steps70)
{
    if (phase == 0) {
        if (!demo_mus_reached(0x0D, 1))     /* OUTTAA.C:39 sync >= 10 */
            return 0;
        set_level(63);                      /* :40-41 */
        for (int k = 0; k < 2; k++) {       /* :42 both pages colour 0 */
            video_fill(0);
            video_set_border(0);
            video_flip();
        }
        f70 = 0;                            /* :45 frame_count = 0 */
        phase = 1;
        steps70 = 0;
    }
    f70 += steps70;
    if (flip_pending) {
        video_flip_wait();
        flip_pending = 0;
    }
    if (pal_pending) {
        set_level(wfade[f]);
        pal_pending = 0;
        if (f >= PAM_STEPS)
            return 1;
    }
    if (!ready && next_dec < PAM_FRAMES && f < PAM_FRAMES) {
#ifdef PART_PROF
        u16 t0 = frt_read();
#endif
        unpack();                           /* frame f, shown at f + 1 */
        ready = 1;
#ifdef PART_PROF
        t_dec = (u16)(frt_read() - t0);
        if (t_dec > t_dec_max)
            t_dec_max = t_dec;
        char buf[40], *q = buf;
        q = text_str(q, "D"); q = text_udec(q, t_dec, 5);
        q = text_str(q, " X"); q = text_udec(q, t_dec_max, 5);
        q = text_str(q, " L"); q = text_udec(q, n_late, 3);
        text_draw(4, 2, buf);
#endif
    }
    if (f70 < PAM_WAIT * (f + 1))           /* :47 */
        return 0;
#ifdef PART_PROF
    if (f70 >= PAM_WAIT * (f + 2))
        n_late++;
#endif
    f++;                                    /* one a call (catch-up cap) */
    if (f <= PAM_FRAMES) {                  /* :50-61 */
        video_flip_request();
        flip_pending = 1;
        ready = 0;
    }
    pal_pending = 1;                        /* :62-63 at the next retrace */
    return 0;
}
