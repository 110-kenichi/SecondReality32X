! PLZPART: the rows of one plasma column in SH-2 code: plz_col in
! sh/part_plz.c (the C there does the edge columns and is the reference;
! the host harness checks the C, PLZ_SELFTEST compares the two).
!
! void plz_col_asm(const plz_col_args *a): a->a16, a->a4, a->b16, a->b4
! (s16 tables by parity, one entry a row), a->a1, a->a2, a->b1, a->b2
! (psini; a2 / b2 move 4 bytes a row), a->d (the frame buffer), a->n
! (rows, >= 1), a->pan (0: a 32-bit word [A B A B] at d; else 16-bit
! [A B] at d and d + 2). d moves 320 bytes a row.
!
! The values are psini 2..125 (PLZ.C:143), so a sum is 4..250: the byte
! loads' sign extension leaves it as it is, no extu needed.
!
! Registers: r1 a16, r2 a4, r3 a1, r4 a2, r5 b16, r6 b4, r7 b1, r8 b2,
! r9 d, r10 n, r11 320, r12 A, r13 / r14 / r0 temporaries. A load's value
! is used two instructions later at the earliest (SH-2 load-use stall).

	.section .data.ramcode,"awx",@progbits
	.align	2

	.global	_plz_col_asm
_plz_col_asm:
	mov.l	r8,@-r15
	mov.l	r9,@-r15
	mov.l	r10,@-r15
	mov.l	r11,@-r15
	mov.l	r12,@-r15
	mov.l	r13,@-r15
	mov.l	r14,@-r15
	mov.l	@(4,r4),r2
	mov.l	@(8,r4),r3
	mov.l	@(12,r4),r0
	mov.l	@(16,r4),r5
	mov.l	@(20,r4),r6
	mov.l	@(24,r4),r7
	mov.l	@(28,r4),r8
	mov.l	@(32,r4),r9
	mov.l	@(36,r4),r10
	mov.l	@(40,r4),r11		! pan
	mov.l	@r4,r1
	mov	r0,r4			! a2
	tst	r11,r11			! T: pan == 0
	mov	#80,r11
	bf/s	.Lpan
	shll2	r11			! 320
1:
	mov.w	@r1+,r0			! lsini16 (A)
	mov.w	@r2+,r13		! lsini4 (A)
	mov.b	@(r0,r3),r12		! a1[..]
	mov	r13,r0
	mov.w	@r5+,r13		! lsini16 (B)
	mov.b	@(r0,r4),r0		! a2[..]
	mov.w	@r6+,r14		! lsini4 (B)
	add	r0,r12			! A
	mov	r13,r0
	mov.b	@(r0,r7),r13		! b1[..]
	mov	r14,r0
	mov.b	@(r0,r8),r0		! b2[..]
	add	#4,r4
	add	#4,r8
	add	r13,r0			! B
	shll8	r12
	or	r0,r12			! A << 8 | B
	mov	r12,r0
	shll16	r0
	or	r0,r12
	dt	r10
	mov.l	r12,@r9
	bf/s	1b
	add	r11,r9
	bra	.Ldone
	nop
.Lpan:
2:
	mov.w	@r1+,r0
	mov.w	@r2+,r13
	mov.b	@(r0,r3),r12
	mov	r13,r0
	mov.w	@r5+,r13
	mov.b	@(r0,r4),r0
	mov.w	@r6+,r14
	add	r0,r12
	mov	r13,r0
	mov.b	@(r0,r7),r13
	mov	r14,r0
	mov.b	@(r0,r8),r0
	add	#4,r4
	add	#4,r8
	add	r13,r0
	shll8	r12
	or	r12,r0			! A << 8 | B
	mov.w	r0,@r9
	mov.w	r0,@(2,r9)
	dt	r10
	bf/s	2b
	add	r11,r9
.Ldone:
	mov.l	@r15+,r14
	mov.l	@r15+,r13
	mov.l	@r15+,r12
	mov.l	@r15+,r11
	mov.l	@r15+,r10
	mov.l	@r15+,r9
	rts
	mov.l	@r15+,r8
