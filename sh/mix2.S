! The mixer's two-voice pass (mix2 in sh/mix_core.h, which is the
! reference: sh/mixer.c mixer_init compares the two at start-up and keeps
! the C one if they differ).
!
! void mix2_asm(s32 *o, mix2_args *a, u32 n, u32 add): n >= 1 samples,
! o[i] (+)= da[pa >> 16] * ga + db[pb >> 16] * gb, pa += sa, pb += sb;
! a = { da, db, pa, sa, pb, sb, ga, gb }, pa / pb written back.
! The gains are 0..128 and the samples s8, so muls.w (16 x 16) is exact.
!
! Registers: r4 o, r6 n, r8 da, r9 db, r10 pa, r11 sa, r12 pb, r13 sb,
! r14 ga, r1 gb, r0 / r2 / r3 temporaries.

	.text
	.align	2

	.global	_mix2_asm
_mix2_asm:
	mov.l	r8,@-r15
	mov.l	r9,@-r15
	mov.l	r10,@-r15
	mov.l	r11,@-r15
	mov.l	r12,@-r15
	mov.l	r13,@-r15
	mov.l	r14,@-r15
	mov.l	@r5,r8
	mov.l	@(4,r5),r9
	mov.l	@(8,r5),r10
	mov.l	@(12,r5),r11
	mov.l	@(16,r5),r12
	mov.l	@(20,r5),r13
	mov.l	@(24,r5),r14
	tst	r7,r7
	bf/s	.Ladd
	mov.l	@(28,r5),r1
.Lstore:
	mov	r10,r0
	shlr16	r0
	mov.b	@(r0,r8),r2
	mov	r12,r0
	shlr16	r0
	mov.b	@(r0,r9),r3
	muls.w	r2,r14
	add	r11,r10
	sts	macl,r2
	muls.w	r3,r1
	add	r13,r12
	sts	macl,r3
	add	r3,r2
	dt	r6
	mov.l	r2,@r4
	bf/s	.Lstore
	add	#4,r4
	bra	.Lend
	nop
.Ladd:
	mov	r10,r0
	shlr16	r0
	mov.b	@(r0,r8),r2
	mov	r12,r0
	shlr16	r0
	mov.b	@(r0,r9),r3
	muls.w	r2,r14
	add	r11,r10
	sts	macl,r2
	muls.w	r3,r1
	add	r13,r12
	sts	macl,r3
	add	r3,r2
	mov.l	@r4,r3
	dt	r6
	add	r3,r2
	mov.l	r2,@r4
	bf/s	.Ladd
	add	#4,r4
.Lend:
	mov.l	r10,@(8,r5)
	mov.l	r12,@(16,r5)
	mov.l	@r15+,r14
	mov.l	@r15+,r13
	mov.l	@r15+,r12
	mov.l	@r15+,r11
	mov.l	@r15+,r10
	mov.l	@r15+,r9
	rts
	mov.l	@r15+,r8
