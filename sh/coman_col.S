! 3DSINFLD: a run of COMAN/THELOOP.INC blocks of one column in SH-2 code:
! run_c in sh/part_coman.c step for step (the notes and the fixed point
! are there; the host harness checks run_c, COMAN_SELFTEST compares the
! two on the SH-2).
!
! void coman_run(coman_st *c, const coman_blk *b, u32 n, const s8 *base):
! n blocks from b of the column whose state is c (loaded, then stored
! back). The tables are cached; a unit runs its 16 columns block range by
! block range (sh/part_coman.c unit), so the columns next to each other
! read the same cache lines.
!
! c: +0 S (s' << 16 | 0, swap.w = the w1 offset s'; COMAN_A: | 0xFFFF,
! offset s' - 65536), +4 D (d' << 16 | 1, swap.w = 65536 + d', the w2
! table; COMAN_A: R1 = 5 i << 17), +8 / +12 their adds, +16 V, +20 K,
! +24 K's add a row, +28 the frame buffer word, +32 R2 = i << 18 and +36
! its add (COMAN_A).
!
! Registers: r1 V (ax << 16 | fraction), r2 K (the seeko add), r3 S, r4 D,
! r5 / r6 their adds, r7 bx << 16, r8 base, r9 frame buffer, r10 block,
! r11 -320 (one row up), r12 blocks left, r13 colour word, r14 K's add a
! row, r0 temporary. COMAN_A: r4 R1, r6 R2, MACL / MACH their adds, r13
! also a temporary in the seek.

	.section .data.ramcode,"awx",@progbits
	.align	2

	.global	_coman_run
_coman_run:
	mov.l	r8,@-r15
	mov.l	r9,@-r15
	mov.l	r10,@-r15
	mov.l	r11,@-r15
	mov.l	r12,@-r15
	mov.l	r13,@-r15
	mov.l	r14,@-r15
	mov.l	r4,@-r15		! the state, for the end
	mov	r5,r10
	mov	r6,r12
	mov	r7,r8
	mov.l	@r4,r3
	mov.l	@(8,r4),r5
	mov.l	@(16,r4),r1
	mov.l	@(20,r4),r2
	mov.l	@(24,r4),r14
	mov.l	@(28,r4),r9
#ifdef COMAN_A
	mov.l	@(12,r4),r0
	lds	r0,macl
	mov.l	@(36,r4),r0
	lds	r0,mach
	mov.l	@(32,r4),r6
#else
	mov.l	@(12,r4),r6
#endif
	mov.l	@(4,r4),r4
	mov	#-80,r11
	shll2	r11			! -320
.Lseek:
	add	r5,r3			! add si, xsina
	swap.w	r3,r0
	mov.b	@(r0,r8),r7		! mov bx, fs:[si]
#ifdef COMAN_A
	sts	macl,r0
	add	r0,r4			! R1: 5 i << 17
	sts	mach,r0
	add	r0,r6			! R2: i << 18
	mov	r4,r0			! 1024 + (5 i >> 5) & 1023
	sett
	rotcr	r0
	shlr16	r0
	shlr2	r0
	shlr2	r0
	shlr	r0
	mov.b	@(r0,r8),r13		! wavesin[k1] / 5 + 40
	mov	r6,r0			! 3072 + (i >> 4) & 1023
	sett
	rotcr	r0
	sett
	rotcr	r0
	shlr16	r0
	shlr2	r0
	shlr2	r0
	mov.b	@(r0,r8),r0		! wavesin[k2] / 6 + 44
	add	r13,r0
	mov.b	@(r0,r8),r0		! (... - 84) * 7 / 9 = w2
#else
	add	r6,r4			! add di, ysina
	swap.w	r4,r0
	mov.b	@(r0,r8),r0
#endif
	add	r0,r7			! add bx, gs:[di]
	mov.w	@r10,r0
	add	r0,r7			! add bx, const
	shll16	r7
	cmp/ge	r7,r1			! cmp ax, bx; jge _@seeko
	bf	.Lhit
.Lseeko:
	add	r2,r1			! add eax, ecx ...
	dt	r12
	bf/s	.Lseek
	add	#8,r10
	bra	.Ldone
	nop
.Lhit:
	mov.w	@(2,r10),r0		! lea dx, [bx + const]; shr dl, 1
	swap.w	r7,r13
	add	r0,r13
	extu.b	r13,r13
	shlr	r13
	mov	r13,r0
	shll8	r13
	or	r0,r13
	mov.l	@(4,r10),r0
	swap.w	r0,r0			! the eax add, integer high
.Lrow:
	add	r0,r1			! add eax, const
	mov.w	r13,@r9			! mov es:[bp], dl
	add	r11,r9
	cmp/ge	r7,r1
	bf/s	.Lrow
	add	r14,r2			! the row's ecx add
	bra	.Lseeko
	nop
.Ldone:
	mov.l	@r15+,r0		! the state
	mov.l	r3,@r0
	mov.l	r4,@(4,r0)
	mov.l	r1,@(16,r0)
	mov.l	r2,@(20,r0)
	mov.l	r9,@(28,r0)
#ifdef COMAN_A
	mov.l	r6,@(32,r0)
#endif
	mov.l	@r15+,r14
	mov.l	@r15+,r13
	mov.l	@r15+,r12
	mov.l	@r15+,r11
	mov.l	@r15+,r10
	mov.l	@r15+,r9
	rts
	mov.l	@r15+,r8
