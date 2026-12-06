! 3DSINFLD: one column of COMAN/THELOOP.INC in SH-2 code: col_c in
! sh/part_coman.c step for step (the notes and the fixed point are there;
! the host harness checks col_c, COMAN_SELFTEST compares the two).
!
! u32 coman_col_asm(const coman_col_args *a): a->s, a->d (si, di + 1:
! the low words count), a->xs, a->ys (xsina1, ysina1), a->p (the frame
! buffer word for vbuf row 199: rows below the image go to the frame
! buffer's spare lines), a->t (W1DTA / W2DTA interleaved: w1[i] at byte
! 2i, w2[i] at 2i + 1), a->blk (THELOOP.INC blocks: s16 bx add, s16 dx
! add, u32 eax add). Returns the word above the last row written.
!
! Registers: r1 V (ax << 16 | fraction), r2 K (the seeko add), r3 si, r4
! di + 1, r5 / r6 the wave adds, r7 bx << 16, r8 table, r9 frame buffer,
! r10 block, r11 -320 (one row up), r12 blocks left, r13 colour word, r14
! K's add a row, r0 temporary.

	.section .data.ramcode,"awx",@progbits
	.align	2

.macro	BLOCKS	m, small=0, nost=0
.Lseek\m:
	add	r5,r3			! add si, xsina
	.if \small			! COMAN_DIAG: 256 bytes of the table
	extu.b	r3,r0
	.else
	extu.w	r3,r0
	.endif
	mov.b	@(r0,r8),r7		! mov bx, fs:[si]
	add	r6,r4			! add di, ysina
	.if \small
	extu.b	r4,r0
	.else
	extu.w	r4,r0
	.endif
	mov.b	@(r0,r8),r0
	add	r0,r7			! add bx, gs:[di]
	mov.w	@r10,r0
	add	r0,r7			! add bx, const
	shll16	r7
	cmp/ge	r7,r1			! cmp ax, bx; jge _@seeko
	bf	.Lhit\m
.Lseeko\m:
	add	r2,r1			! add eax, ecx ...
	dt	r12
	bf/s	.Lseek\m
	add	#8,r10
	bra	.Ldone\m
	nop
.Lhit\m:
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
.Lrow\m:
	add	r0,r1			! add eax, const
	.if \nost			! COMAN_DIAG: no store
	nop
	.else
	mov.w	r13,@r9			! mov es:[bp], dl
	.endif
	add	r11,r9
	cmp/ge	r7,r1
	bf/s	.Lrow\m
	add	r14,r2			! the row's ecx add
	bra	.Lseeko\m
	nop
.Ldone\m:
.endm

.macro	COLFN	name, sfx, small=0, nost=0
	.global	_\name
_\name:
	mov.l	r8,@-r15
	mov.l	r9,@-r15
	mov.l	r10,@-r15
	mov.l	r11,@-r15
	mov.l	r12,@-r15
	mov.l	r13,@-r15
	mov.l	r14,@-r15
	mov.l	@r4,r3
	mov.l	@(8,r4),r5
	mov.l	@(12,r4),r6
	mov.l	@(16,r4),r9
	mov.l	@(20,r4),r8
	mov.l	@(24,r4),r10
	mov.l	@(4,r4),r4
	add	r5,r3			! block 0: only its seeko
	add	r6,r4
	add	#8,r10
	mov.l	.Lv0\sfx,r1
	mov.l	.Lk1\sfx,r2
	mov	#-80,r11
	shll2	r11			! -320
	mov	#10,r14
	shll8	r14			! 0x0A00
	mov	#63,r12
	BLOCKS	1\sfx, \small, \nost
	shll	r5			! xsina2 = xsina1 * 2
	shll	r6
	shll	r2			! K = 2 K + 0x10000
	mov	#1,r0
	shll16	r0
	add	r0,r2
	shll	r14			! 0x1400
	mov	#64,r12
	BLOCKS	2\sfx, \small, \nost
	mov	r9,r0
	mov.l	@r15+,r14
	mov.l	@r15+,r13
	mov.l	@r15+,r12
	mov.l	@r15+,r11
	mov.l	@r15+,r10
	mov.l	@r15+,r9
	rts
	mov.l	@r15+,r8

	.align	2
.Lv0\sfx:	.long	0xFFF9EC00		! COMAN_V0
.Lk1\sfx:	.long	0xFFF9EC01		! COMAN_K1
.endm

	COLFN	coman_col_asm, a
#ifdef COMAN_DIAG
	COLFN	coman_col_ns, b, 0, 1
	COLFN	coman_col_sm, c, 1, 0
	COLFN	coman_col_nssm, d, 1, 1
#endif
