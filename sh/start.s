! SecondReality32X: ROM header, SH2 vectors and start-up.
! Derived from marsdev examples/32x-skeleton/sh_src/mars_start.s
! (Chilly Willy, MIT License, https://github.com/andwn/marsdev).
! Changes: header strings, checksum word, slave status clear, helpers trimmed.
! Must be the first object in the SH2 link (ROM header at offset 0).

	.text

	.org 0

		.long	0x01000000
	.rept	63
		.long	0x000003F0
	.endr

		.ascii	"SEGA 32X        "
		.ascii	"(C)SR32X 2026.12"
		.ascii	"SECOND REALITY 32X                              "
		.ascii	"SECOND REALITY 32X                              "
		.ascii	"GM SR32X-00   "
		.word	0x0000			/* 0x18E checksum. 0 = the 68000 security code (md/start.s blob:
					   move.w 0x18E(a0),d6 / tst.w d6 / beq) skips the compare with
					   the SH2 boot ROM checksum. */
		.ascii	"J               "
		.long	0x000000
		.long	0x3FFFFF		/* ROM end: patched to size-1 by tools/fixrom.py */
		.long	0xFF0000
		.long	0xFFFFFF
		.long	0x20202020
		.long	0x20202020
		.long	0x20202020
		.ascii	"            "
		.ascii	"                                        "
		.ascii	"JUE             "

/* M68000 jmp (addr).l */
.macro	md_jmp	_addr
	.word	0x4EF9,\_addr>>16,\_addr&0xFFFF
.endm
/* M68000 jsr (addr).l */
.macro	md_jsr	_addr
	.word	0x4EB9,\_addr>>16,\_addr&0xFFFF
.endm

		md_jmp	0x880800	/* reset = hot start */
		md_jsr	0x880806	/* EX_BusError */
		md_jsr	0x880806	/* EX_AddrError */
		md_jsr	0x880806	/* EX_IllInstr */
		md_jsr	0x880806	/* EX_DivByZero */
		md_jsr	0x880806	/* EX_CHK */
		md_jsr	0x880806	/* EX_TrapV */
		md_jsr	0x880806	/* EX_Priviledge */
		md_jsr	0x880806	/* EX_Trace */
		md_jsr	0x880806	/* EX_LineA */
		md_jsr	0x880806	/* EX_LineF */
		.space	72			/* reserved */
		md_jsr	0x880806	/* EX_Spurious */
		md_jsr	0x880806	/* EX_Level1 */
		md_jsr	0x880806	/* EX_Level2 */
		md_jsr	0x880806	/* EX_Level3 */
		md_jmp	0x88080C	/* EX_Level4 HBlank */
		md_jsr	0x880806	/* EX_Level5 */
		md_jmp	0x880812	/* EX_Level6 VBlank */
		md_jsr	0x880806	/* EX_Level7 */
		md_jsr	0x880806	/* EX_Trap0 */
		md_jsr	0x880806	/* EX_Trap1 */
		md_jsr	0x880806	/* EX_Trap2 */
		md_jsr	0x880806	/* EX_Trap3 */
		md_jsr	0x880806	/* EX_Trap4 */
		md_jsr	0x880806	/* EX_Trap5 */
		md_jsr	0x880806	/* EX_Trap6 */
		md_jsr	0x880806	/* EX_Trap7 */
		md_jsr	0x880806	/* EX_Trap8 */
		md_jsr	0x880806	/* EX_Trap9 */
		md_jsr	0x880806	/* EX_TrapA */
		md_jsr	0x880806	/* EX_TrapB */
		md_jsr	0x880806	/* EX_TrapC */
		md_jsr	0x880806	/* EX_TrapD */
		md_jsr	0x880806	/* EX_TrapE */
		md_jsr	0x880806	/* EX_TrapF */
		.space	166			/* reserved */

MARS_HEADER:
		.ascii	"SECOND REALITY  "	/* module name (16 chars) */
		.long	0x00000000			/* version */
		.long	_stext				/* Source (in ROM) */
		.long	0x00000000			/* Destination (in SDRAM) */
		.long	_sdata				/* Size */
		.long	0x06000240			/* Master SH2 Jump */
		.long	0x06000244			/* Slave SH2 Jump */
		.long	0x06000000			/* Master SH2 VBR */
		.long	0x06000120			/* Slave SH2 VBR */

! Standard MD startup code at 0x3F0
M68K_CODE:
		.incbin "md_start.bin"


	.data

! Master Vector Base Table at 0x06000000

		.long   mstart      /* Cold Start PC */
		.long   0x0603F000  /* Cold Start SP 0x0603F000*/
		.long   mstart      /* Manual Reset PC */
		.long   0x0603F000  /* Manual Reset SP */
		.long   main_err    /* Illegal instruction */
		.long   0x00000000  /* reserved */
		.long   main_err    /* Invalid slot instruction */
		.long   0x20100400  /* reserved */
		.long   0x20100420  /* reserved */
		.long   main_err    /* CPU address error */
		.long   main_err    /* DMA address error */
		.long   main_err    /* NMI vector */
		.long   main_err    /* User break vector */
		.space  76          /* reserved */
		.long   main_err    /* TRAPA #32 */
		.long   main_err    /* TRAPA #33 */
		.long   main_err    /* TRAPA #34 */
		.long   main_err    /* TRAPA #35 */
		.long   main_err    /* TRAPA #36 */
		.long   main_err    /* TRAPA #37 */
		.long   main_err    /* TRAPA #38 */
		.long   main_err    /* TRAPA #39 */
		.long   main_err    /* TRAPA #40 */
		.long   main_err    /* TRAPA #41 */
		.long   main_err    /* TRAPA #42 */
		.long   main_err    /* TRAPA #43 */
		.long   main_err    /* TRAPA #44 */
		.long   main_err    /* TRAPA #45 */
		.long   main_err    /* TRAPA #46 */
		.long   main_err    /* TRAPA #47 */
		.long   main_err    /* TRAPA #48 */
		.long   main_err    /* TRAPA #49 */
		.long   main_err    /* TRAPA #50 */
		.long   main_err    /* TRAPA #51 */
		.long   main_err    /* TRAPA #52 */
		.long   main_err    /* TRAPA #53 */
		.long   main_err    /* TRAPA #54 */
		.long   main_err    /* TRAPA #55 */
		.long   main_err    /* TRAPA #56 */
		.long   main_err    /* TRAPA #57 */
		.long   main_err    /* TRAPA #58 */
		.long   main_err    /* TRAPA #59 */
		.long   main_err    /* TRAPA #60 */
		.long   main_err    /* TRAPA #61 */
		.long   main_err    /* TRAPA #62 */
		.long   main_err    /* TRAPA #63 */
		.long   main_irq    /* Level 1 IRQ */
		.long   main_irq    /* Level 2 & 3 IRQ's */
		.long   main_irq    /* Level 4 & 5 IRQ's */
		.long   main_irq    /* PWM interupt */
		.long   main_irq    /* Command interupt */
		.long   main_irq    /* H Blank interupt */
		.long   main_irq    /* V Blank interupt */
		.long   main_irq    /* Reset Button */

! Slave Vector Base Table at 0x06000120

		.long   sstart      /* Cold Start PC */
		.long   0x06040000  /* Cold Start SP */
		.long   sstart      /* Manual Reset PC */
		.long   0x06040000  /* Manual Reset SP */
		.long   slav_err    /* Illegal instruction */
		.long   0x00000000  /* reserved */
		.long   slav_err    /* Invalid slot instruction */
		.long   0x20100400  /* reserved */
		.long   0x20100420  /* reserved */
		.long   slav_err    /* CPU address error */
		.long   slav_err    /* DMA address error */
		.long   slav_err    /* NMI vector */
		.long   slav_err    /* User break vector */
		.space  76          /* reserved */
		.long   slav_err    /* TRAPA #32 */
		.long   slav_err    /* TRAPA #33 */
		.long   slav_err    /* TRAPA #34 */
		.long   slav_err    /* TRAPA #35 */
		.long   slav_err    /* TRAPA #36 */
		.long   slav_err    /* TRAPA #37 */
		.long   slav_err    /* TRAPA #38 */
		.long   slav_err    /* TRAPA #39 */
		.long   slav_err    /* TRAPA #40 */
		.long   slav_err    /* TRAPA #41 */
		.long   slav_err    /* TRAPA #42 */
		.long   slav_err    /* TRAPA #43 */
		.long   slav_err    /* TRAPA #44 */
		.long   slav_err    /* TRAPA #45 */
		.long   slav_err    /* TRAPA #46 */
		.long   slav_err    /* TRAPA #47 */
		.long   slav_err    /* TRAPA #48 */
		.long   slav_err    /* TRAPA #49 */
		.long   slav_err    /* TRAPA #50 */
		.long   slav_err    /* TRAPA #51 */
		.long   slav_err    /* TRAPA #52 */
		.long   slav_err    /* TRAPA #53 */
		.long   slav_err    /* TRAPA #54 */
		.long   slav_err    /* TRAPA #55 */
		.long   slav_err    /* TRAPA #56 */
		.long   slav_err    /* TRAPA #57 */
		.long   slav_err    /* TRAPA #58 */
		.long   slav_err    /* TRAPA #59 */
		.long   slav_err    /* TRAPA #60 */
		.long   slav_err    /* TRAPA #61 */
		.long   slav_err    /* TRAPA #62 */
		.long   slav_err    /* TRAPA #63 */
		.long   slav_irq    /* Level 1 IRQ */
		.long   slav_irq    /* Level 2 & 3 IRQ's */
		.long   slav_irq    /* Level 4 & 5 IRQ's */
		.long   slav_irq    /* PWM interupt */
		.long   slav_irq    /* Command interupt */
		.long   slav_irq    /* H Blank interupt */
		.long   slav_irq    /* V Blank interupt */
		.long   slav_irq    /* Reset Button */

! The main SH2 starts here at 0x06000240

mstart:
		bra     mcont
		nop

! The slave SH2 starts here at 0x06000244

sstart:
		bra     scont
		nop

! Each section of code below has its own data table so that the code
! can be extended without worrying about the offsets becoming too big.
! This results in duplicate entries, but not so many that we care. :)

mcont:
! clear interrupt flags
		mov.l   _master_int_clr,r1
		mov.w   r0,@-r1     /* PWM INT clear */
		mov.w   r0,@r1
		mov.w   r0,@-r1     /* CMD INT clear */
		mov.w   r0,@r1
		mov.w   r0,@-r1     /* H INT clear */
		mov.w   r0,@r1
		mov.w   r0,@-r1     /* V INT clear */
		mov.w   r0,@r1
		mov.w   r0,@-r1     /* VRES INT clear */
		mov.w   r0,@r1

		mov.l   _master_stk,r15
! purge cache and turn it off
		mov.l   _master_cctl,r0
		mov     #0x10,r1
		mov.b   r1,@r0

! clear bss
		mov     #0,r0
		mov.l   _master_bss_start,r1
		mov.l   _master_bss_end,r2
	0:
		mov.l   r0,@r1
		cmp/eq  r1,r2
		bf/s    0b
		add     #4,r1

! wait for 68000 to finish init
		mov.l   _master_sts,r0
		mov.l   _master_ok,r1
	1:
		mov.l   @r0,r2
		nop
		nop
		cmp/eq  r1,r2
		bt      1b

! do all initializers
		mov.l   _master_do_init,r0
		jsr     @r0
		nop

! let Slave SH2 run (r0 is reloaded: after the jsr above it no longer
! points at COMM0 as the skeleton assumed)
		mov.l   _master_sts,r0
		mov     #0,r1
		mov.l   r1,@(4,r0)  /* clear slave status (COMM4) */

		mov     #0x80,r0
		mov.l   _master_adapter,r1
		mov.b   r0,@r1      /* set FM */
		mov     #0x00,r0
		mov.b   r0,@(1,r1)  /* set int enables */
		mov     #0x20,r0
		ldc     r0,sr       /* allow ints */

! purge cache, turn it on, and run main()
		mov.l   _master_cctl,r0
		mov     #0x11,r1
		mov.b   r1,@r0
		mov.l   _master_go,r0
		jsr     @r0
		nop

! do all finishers
		mov.l   _master_do_fini,r0
		jsr     @r0
		nop
	2:
		bra     2b
		nop

		.align   2
_master_int_clr:
		.long   0x2000401E  /* one word passed last int clr reg */
_master_stk:
		.long   0x0603F000  /* Cold Start SP */
_master_sts:
		.long   0x20004020
_master_ok:
		.ascii  "M_OK"
_master_adapter:
		.long   0x20004000
_master_cctl:
		.long   0xFFFFFE92
_master_go:
		.long   _m_main

_master_bss_start:
		.long   __bss_start
_master_bss_end:
		.long   __end
_master_do_init:
		.long   __INIT_SECTION__
_master_do_fini:
		.long   __FINI_SECTION__

scont:
! clear interrupt flags
		mov.l   _slave_int_clr,r1
		mov.w   r0,@-r1     /* PWM INT clear */
		mov.w   r0,@r1
		mov.w   r0,@-r1     /* CMD INT clear */
		mov.w   r0,@r1
		mov.w   r0,@-r1     /* H INT clear */
		mov.w   r0,@r1
		mov.w   r0,@-r1     /* V INT clear */
		mov.w   r0,@r1
		mov.w   r0,@-r1     /* VRES INT clear */
		mov.w   r0,@r1

		mov.l   _slave_stk,r15
! wait for Master SH2 and 68000 to finish init
		mov.l   _slave_sts,r0
		mov.l   _slave_ok,r1
	1:
		mov.l   @r0,r2
		nop
		nop
		cmp/eq  r1,r2
		bt      1b

		mov.l   _slave_adapter,r1
		mov     #0x00,r0
		mov.b   r0,@(1,r1)  /* set int enables (different from master despite same address!) */
		mov     #0x20,r0
		ldc     r0,sr       /* allow ints */

! purge cache, turn it on, and run slave()
		mov.l   _slave_cctl,r0
		mov     #0x11,r1
		mov.b   r1,@r0
		mov.l   _slave_go,r0
		jmp     @r0
		nop

		.align   2
_slave_int_clr:
		.long   0x2000401E  /* one word passed last int clr reg */
_slave_stk:
		.long   0x06040000  /* Cold Start SP */
_slave_sts:
		.long   0x20004024
_slave_ok:
		.ascii  "S_OK"
_slave_adapter:
		.long   0x20004000
_slave_cctl:
		.long   0xFFFFFE92
_slave_go:
		.long   _s_main

! Master exception handler

main_err:
		rte
		nop

! Master IRQ handler

main_irq:
		mov.l   r0,@-r15

		stc     sr,r0       /* SR holds IRQ level in I3-I0 */
		shlr2   r0
		and     #0x38,r0
		cmp/eq  #0x28,r0
		bt      main_h_irq
		cmp/eq  #0x18,r0
		bt      main_pwm_irq
		cmp/eq  #0x30,r0
		bt      main_v_irq
		cmp/eq  #0x20,r0
		bt      main_cmd_irq
		cmp/eq  #0x38,r0
		bt      main_vres_irq

		mov.l   @r15+,r0
		rte
		nop

main_v_irq:
		mov.l   r1,@-r15

		mov.l   mvi_mars_adapter,r1
		mov.w   r0,@(0x16,r1)   /* clear V IRQ */
		nop
		nop
		nop
		nop

		! count VBlanks and time them with the FRT (sh/vbl.h g_vbl:
		! +0 count, +4 FRT ticks since the previous VBlank, +8 last FRC,
		! +12 the sum of +4: 32-bit ticks, sh/vbl.h vbl_ticks32)
		mov.l   r2,@-r15
		mov.l   r3,@-r15
		mov.l   mvi_frc,r2
		mov.b   @r2,r3          /* FRCH first: latches FRCL */
		mov.b   @(1,r2),r0      /* FRCL */
		extu.b  r3,r3
		shll8   r3
		extu.b  r0,r0
		or      r0,r3           /* r3 = FRC */
		mov.l   mvi_vbl,r1
		mov.l   @(8,r1),r0
		mov.l   r3,@(8,r1)
		sub     r0,r3
		extu.w  r3,r3           /* 16-bit difference */
		mov.l   r3,@(4,r1)
		mov.l   @(12,r1),r0
		add     r3,r0
		mov.l   r0,@(12,r1)
		mov.l   @r1,r0
		add     #1,r0
		mov.l   r0,@r1
		mov.l   @r15+,r3
		mov.l   @r15+,r2

		mov.l   @r15+,r1
		mov.l   @r15+,r0
		rte
		nop

		.align  2
mvi_mars_adapter:
		.long   0x20004000
mvi_frc:
		.long   0xFFFFFE12
mvi_vbl:
		.long   _g_vbl

main_h_irq:
		mov.l   r1,@-r15

		mov.l   mhi_mars_adapter,r1
		mov.w   r0,@(0x18,r1)   /* clear H IRQ */
		nop
		nop
		nop
		nop

		! handle H IRQ

		mov.l   @r15+,r1
		mov.l   @r15+,r0
		rte
		nop

		.align  2
mhi_mars_adapter:
		.long   0x20004000

main_cmd_irq:
		mov.l   r1,@-r15

		mov.l   mci_mars_adapter,r1
		mov.w   r0,@(0x1A,r1)   /* clear CMD IRQ */
		nop
		nop
		nop
		nop

		! handle CMD IRQ

		mov.l   @r15+,r1
		mov.l   @r15+,r0
		rte
		nop

		.align  2
mci_mars_adapter:
		.long   0x20004000

main_pwm_irq:
		mov.l   r1,@-r15

		mov.l   mpi_mars_adapter,r1
		mov.w   r0,@(0x1C,r1)   /* clear PWM IRQ */
		nop
		nop
		nop
		nop

		! handle PWM IRQ

		mov.l   @r15+,r1
		mov.l   @r15+,r0
		rte
		nop

		.align  2
mpi_mars_adapter:
		.long   0x20004000

main_vres_irq:
		mov.l   mvri_mars_adapter,r1
		mov.w   r0,@(0x14,r1)   /* clear VRES IRQ */
		nop
		nop
		nop
		nop

		mov     #0x0D,r0    /* mask levels 1-13: block normal ints, but not a */
		shll2   r0          /* further VRES (level 14) while the reset button */
		shll2   r0          /* is still held (d32xr crt0.s:785 and :1227; the */
		ldc     r0,sr       /* marsdev skeleton used 0x0F = VRES masked too) */

		mov.l   mvri_master_stk,r15
		mov.l   mvri_master_vres,r0
		jmp     @r0
		nop

		.align  2
mvri_mars_adapter:
		.long   0x20004000
mvri_master_stk:
		.long   0x0603F000  /* Cold Start SP */
mvri_master_vres:
		.long   main_reset

! Slave exception handler

slav_err:
		rte
		nop

! Slave IRQ handler

slav_irq:
		mov.l   r0,@-r15

		stc     sr,r0       /* SR holds IRQ level I3-I0 */
		shlr2   r0
		and     #0x38,r0
		cmp/eq  #0x28,r0
		bt      slav_h_irq
		cmp/eq  #0x18,r0
		bt      slav_pwm_irq
		cmp/eq  #0x30,r0
		bt      slav_v_irq
		cmp/eq  #0x20,r0
		bt      slav_cmd_irq
		cmp/eq  #0x38,r0
		bt      slav_vres_irq
		cmp/eq  #0x10,r0
		bt      slav_dma_irq    /* level 4: DMA channel 1 end (VCR1 = 66, sh/mixer.c) */

		mov.l   @r15+,r0
		rte
		nop

! Call a C handler from an interrupt: r0 = function, the interrupted r0 is
! already on the stack. Saves what the C ABI lets the callee change.
slav_call_c:
		mov.l   r1,@-r15
		mov.l   r2,@-r15
		mov.l   r3,@-r15
		mov.l   r4,@-r15
		mov.l   r5,@-r15
		mov.l   r6,@-r15
		mov.l   r7,@-r15
		sts.l   pr,@-r15
		sts.l   mach,@-r15
		sts.l   macl,@-r15
		jsr     @r0
		nop
		lds.l   @r15+,macl
		lds.l   @r15+,mach
		lds.l   @r15+,pr
		mov.l   @r15+,r7
		mov.l   @r15+,r6
		mov.l   @r15+,r5
		mov.l   @r15+,r4
		mov.l   @r15+,r3
		mov.l   @r15+,r2
		mov.l   @r15+,r1
		mov.l   @r15+,r0
		rte
		nop

slav_dma_irq:
		mov.l   sdi_handler,r0
		bra     slav_call_c
		nop

		.align  2
sdi_handler:
		.long   _mixer_dma_irq

slav_v_irq:
		mov.l   r1,@-r15

		mov.l   svi_mars_adapter,r1
		mov.w   r0,@(0x16,r1)   /* clear V IRQ */
		nop
		nop
		nop
		nop

		! handle V IRQ: _slave_vbl (sh/slave.c; the slave's V interrupt is
		! enabled only by the PWM_WATCH measurement build)
		mov.l   @r15+,r1
		mov.l   svi_handler,r0
		bra     slav_call_c
		nop

		.align  2
svi_mars_adapter:
		.long   0x20004000
svi_handler:
		.long   _slave_vbl

slav_h_irq:
		mov.l   r1,@-r15

		mov.l   shi_mars_adapter,r1
		mov.w   r0,@(0x18,r1)   /* clear H IRQ */
		nop
		nop
		nop
		nop

		! handle H IRQ

		mov.l   @r15+,r1
		mov.l   @r15+,r0
		rte
		nop

		.align  2
shi_mars_adapter:
		.long   0x20004000

slav_cmd_irq:
		mov.l   r1,@-r15

		mov.l   sci_mars_adapter,r1
		mov.w   r0,@(0x1A,r1)   /* clear CMD IRQ */
		nop
		nop
		nop
		nop

		! handle CMD IRQ: a packet from the 68000 (sh/mixer.c)
		mov.l   @r15+,r1
		mov.l   sci_handler,r0
		bra     slav_call_c
		nop

		.align  2
sci_mars_adapter:
		.long   0x20004000
sci_handler:
		.long   _mixer_cmd_irq

slav_pwm_irq:
		mov.l   r1,@-r15

		mov.l   spi_mars_adapter,r1
		mov.w   r0,@(0x1C,r1)   /* clear PWM IRQ */
		nop
		nop
		nop
		nop

		! handle PWM IRQ

		mov.l   @r15+,r1
		mov.l   @r15+,r0
		rte
		nop

		.align  2
spi_mars_adapter:
		.long   0x20004000

slav_vres_irq:
		mov.l   svri_mars_adapter,r1
		mov.w   r0,@(0x14,r1)   /* clear VRES IRQ */
		nop
		nop
		nop
		nop

		mov     #0x0D,r0    /* mask levels 1-13: block normal ints, but not a */
		shll2   r0          /* further VRES (level 14) while the reset button */
		shll2   r0          /* is still held (d32xr crt0.s:785 and :1227; the */
		ldc     r0,sr       /* marsdev skeleton used 0x0F = VRES masked too) */

		mov.l   svri_slave_stk,r15
		mov.l   svri_slave_vres,r0
		jmp     @r0
		nop

		.align  2
svri_mars_adapter:
		.long   0x20004000
svri_slave_stk:
		.long   0x06040000  /* Cold Start SP */
svri_slave_vres:
		.long   slav_reset


! Cache clear line function
! On entry: r4 = ptr - should be 16 byte aligned

		.align  4
		.global _CacheClearLine
_CacheClearLine:
		mov.l   _cache_flush,r0
		or      r0,r4
		mov     #0,r0
		mov.l   r0,@r4
		rts
		nop

		.align  2

_cache_flush:
		.long   0x40000000

! Cache control function
! On entry: r4 = cache mode => 0x10 = CP, 0x08 = TW, 0x01 = CE

		.align  4
		.global _CacheControl
_CacheControl:
		mov.l   _sh2_cctl,r0
		mov.b   r4,@r0
		rts
		nop

		.align  2

_sh2_cctl:
		.long   0xFFFFFE92

		.align  2

		.text

main_reset:
! do any master SH2 specific reset code here

		mov.l   slav_st,r0
		mov.l   slav_ok,r1
	0:
		mov.l   @r0,r2
		nop
		nop
		cmp/eq  r1,r2
		bf      0b          /* wait for slave */

		! recopy rom data to sdram

		mov.l   rom_header,r1
		mov.l   @r1,r2      /* src relative to start of rom */
		mov.l   @(4,r1),r3  /* dst relative to start of sdram */
		mov.l   @(8,r1),r4  /* size (longword aligned) */
		mov.l   rom_start,r1
		add     r1,r2
		mov.l   sdram_start,r1
		add     r1,r3
		shlr2   r4          /* number of longs */
		add     #-1,r4
	1:
		mov.l   @r2+,r0
		mov.l   r0,@r3
		add     #4,r3
		dt      r4
		bf      1b

		mov.l   main_st,r0
		mov.l   main_ok,r1
		mov.l   r1,@r0      /* tell everyone reset complete */

		mov.l   main_go,r0
		jmp     @r0
		nop

slav_reset:
! do any slave SH2 specific reset code here
! VRES does not reset the SH2's DMAC: the mixer's channel 1 may still be
! running, or have ended with TE = 1 and its interrupt pending. Stop it
! before interrupts are allowed again in scont (TE clears when 0 is written
! after reading 1, d32xr marshw.c:1130; DMAOR AE/NMIF the same way).
		mov.l   sr_chcr1,r1
		mov.l   @r1,r0
		mov     #0,r0
		mov.l   r0,@r1
		mov.l   sr_dmaor,r1
		mov.l   @r1,r0
		mov     #0,r0
		mov.l   r0,@r1

		mov.l   slav_st,r0
		mov.l   slav_ok,r1
		mov.l   r1,@r0      /* tell master to start reset */

		mov.l   main_st,r0
		mov.l   main_ok,r1
	0:
		mov.l   @r0,r2
		nop
		nop
		cmp/eq  r1,r2
		bf      0b          /* wait for master to do the work */

		mov.l   slav_go,r0
		jmp     @r0
		nop

		.align  2
main_st:
		.long   0x20004020
main_ok:
		.ascii  "M_OK"
main_go:
		.long   mstart
rom_header:
		.long   0x220003D4
rom_start:
		.long   0x22000000
sdram_start:
		.long   0x26000000

sr_chcr1:
		.long   0xFFFFFF9C
sr_dmaor:
		.long   0xFFFFFFB0
slav_st:
		.long   0x20004024
slav_ok:
		.ascii  "S_OK"
slav_go:
		.long   sstart


		.global _start
_start:
