/*
 * Part runner (master SH2, sh/demo.c) and helpers for the parts.
 *
 * Each part has init() and frame(steps). The runner calls frame() once at
 * the start of every VBlank with the number of 70 Hz frames that passed:
 * the original runs one step per VGA retrace at 70 Hz, the 32X has 60 Hz,
 * so steps = 70/60 per VBlank, accumulated without drift (AGENTS.md
 * "70Hz -> 60Hz"). frame() returns 1 when the part has finished
 * (the original part's own end condition).
 */
#ifndef DEMO_H
#define DEMO_H

#include "hw.h"

typedef struct {
    const char *name;
    void (*init)(void);
    int (*frame)(u32 steps70);
} part_def;

/* ROM data: SH2 address of directory entry i (common/sound_ipc.h) */
const u8 *demo_data(u32 index, u32 *size);

/* Music position heard now: order << 8 | row (sh/mixer.c s_ord_row) */
u32 demo_mus_pos(void);
/* "reached or passed" (AGENTS.md): position now >= order:row */
int demo_mus_reached(u32 order, u32 row);

/* Palette in the original's VGA form: 256 x RGB, 0..63 per component.
 * demo_dac is the DAC as the part's setpalarea() calls left it;
 * demo_dac_upload converts it to the 32X palette (5 bits: value >> 1). */
extern u8 demo_dac[768];
void demo_dac_upload(void);

/* DIS dis_musplus() (distance to the music's next "plus" mark, -32..31)
 * and its "reached or passed" wait; *armed = 0 when the part starts */
int demo_musplus(void);
#ifdef SND_DIAG
/* the sound diagnosis line (sh/mixer.c SND_DIAG): G stale buffers, E PWM
 * FIFO empty, F early mixes in the interrupt, U missing tick records,
 * P order.row of the last G / E */
void demo_snd_line(char *q);
#endif
/* the running part is the first one run (START_PART): the C++ version's
 * Shim::isDemoFirstPart(), e.g. Parts/COMAN/COMAN_MAIN.cpp:240 */
extern int demo_first;
int demo_musplus_reached(int *armed, int lo);

/* DIS dis_sync() (DIS/DISINT.ASM sync_10): the part number for the music
 * position (a threshold, so ">= n" is "reached or passed") */
int demo_sync(void);

/* U2.ASM restartmus: the 68000 starts module song (0/1) at order */
void demo_music(u32 song, u32 order);

/* 320x200 8bpp picture (tools/make_data.py) into the back buffer */
void demo_draw_picture(const u8 *pixels);

void lens_init(void);
int lens_frame(u32 steps70);
void lens_slave(u32 kind, u32 a, const void *b, u32 seq);   /* slave SH2 job */
void plz_init(void);
int plz_frame(u32 steps70);
void plz_slave(u32 kind, u32 a, const void *b, u32 seq);   /* slave SH2 job */
void coman_init(void);
int coman_frame(u32 steps70);
void coman_slave(u32 kind, u32 a, const void *b, u32 seq);   /* slave SH2 job */
void jplogo_init(void);
int jplogo_frame(u32 steps70);
void jplogo_slave(u32 kind, u32 a, const void *b, u32 seq);  /* slave SH2 job */
void alku_init(void);
int alku_frame(u32 steps70);
void pam_init(void);
int pam_frame(u32 steps70);
void beglogo_init(void);
int beglogo_frame(u32 steps70);
void endlogo_init(void);
int endlogo_frame(u32 steps70);
void tunneli_init(void);
int tunneli_frame(u32 steps70);
void mntscrl_init(void);
int mntscrl_frame(u32 steps70);
void mntscrl_slave(u32 kind, u32 a, const void *b, u32 seq);
void rayscrl_slave(u32 kind, u32 a, const void *b, u32 seq);   /* slave SH2 jobs */   /* slave SH2 jobs */
void rayscrl_init(void);
int rayscrl_frame(u32 steps70);
void minvball_init(void);
int minvball_frame(u32 steps70);
void minvball_slave(u32 kind, u32 a, const void *b, u32 seq);   /* slave SH2 job */
void endscrl_init(void);
int endscrl_frame(u32 steps70);
void cred_init(void);
int cred_frame(u32 steps70);
void techno_init(void);
int techno_frame(u32 steps70);
void techno_slave(u32 kind, u32 a, const void *b, u32 seq);   /* slave SH2 job */
void panic_init(void);
int panic_frame(u32 steps70);
void glenz_init(void);
int glenz_frame(u32 steps70);
void glenz_slave(u32 kind, u32 a, const void *b, u32 seq);   /* slave SH2 job */
void u2a_init(void);
int u2a_frame(u32 steps70);
void u2e_init(void);
int u2e_frame(u32 steps70);

#endif
