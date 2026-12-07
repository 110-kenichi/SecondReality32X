/* Slave SH2 PWM mixer (sh/mixer.c). */
#ifndef MIXER_H
#define MIXER_H

void mixer_init(void);      /* slave, before its main loop; about 2 s (PWM ramp) */
void mixer_dma_irq(void);   /* sh/start.s: slave level 4 (DMA channel 1 end) */
void mixer_cmd_irq(void);
int mixer_poll_piece(void); /* slave main loop: one piece of it; 0 if none */
int mixer_pending(void);    /* slave: a queued buffer is not mixed yet */
/* FRT counts all buffer mixes took so far (slave; for the job profile) */
extern volatile u32 mixer_ticks_sum;
#ifdef MIX_AB
extern u32 mix_ab[2][2];    /* [old][0] counts, [1] buffers (measurement) */
#endif   /* sh/start.s: slave level 8 (CMD from the 68000) */

#endif
