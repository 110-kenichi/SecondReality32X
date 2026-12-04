/*
 * 68000 main loop (first stage: no sound yet).
 *
 * Every MD VBlank it publishes the VBlank counter, pad 1 and the console
 * version register to the SH2s through the COMM registers. The 68000 is the
 * only writer of these registers after start-up.
 *
 * The loop runs from Work RAM so the 68000 does not hold the ROM bus while
 * the SH2s read ROM (section .ramcode is linked into .data by md/md.ld;
 * same advice as marsdev 32x-skeleton md_main.c).
 */
#include <stdint.h>
#include "common.h"

static volatile uint16_t *const comm8  = (volatile uint16_t *)MARS_COMM8;
static volatile uint16_t *const comm10 = (volatile uint16_t *)MARS_COMM10;
static volatile uint32_t *const comm12 = (volatile uint32_t *)MARS_COMM12;
static volatile uint16_t *const vdp_ctrl = (volatile uint16_t *)VDP_CTRL_PORT;
static volatile uint8_t  *const io_version = (volatile uint8_t *)IO_VERSION;

extern uint16_t read_pad1(void);

__attribute__((section(".ramcode"), noreturn))
void main(void)
{
    uint32_t vbl = 0;
    *comm10 = *io_version;
    for (;;) {
        /* VDP status bit 3 = VBlank. Wait for its rising edge.
         * (68000 interrupts stay off, as in the skeleton.) */
        while (*vdp_ctrl & 8) ;
        while (!(*vdp_ctrl & 8)) ;
        *comm8 = read_pad1();
        *comm12 = ++vbl;
    }
}
