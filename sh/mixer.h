/* Slave SH2 PWM mixer (sh/mixer.c). */
#ifndef MIXER_H
#define MIXER_H

void mixer_init(void);      /* slave, before its main loop; about 2 s (PWM ramp) */
void mixer_dma_irq(void);   /* sh/start.s: slave level 4 (DMA channel 1 end) */
void mixer_cmd_irq(void);
void mixer_poll(void);      /* slave main loop: mix what the DMA interrupt queued */
/* FRT counts all buffer mixes took so far (slave; for the job profile) */
extern volatile u32 mixer_ticks_sum;   /* sh/start.s: slave level 8 (CMD from the 68000) */

#endif
