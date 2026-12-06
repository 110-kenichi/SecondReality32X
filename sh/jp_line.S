! JPLOGO: one zoomed line, pixels 32..287 (line_draw in sh/part_jplogo.c is
! the C version of the same; JP_SELFTEST compares the two).
!
! void jp_line_asm(volatile u32 *d, const u8 *src, const u16 *map, u32 n):
! n groups of 4 longs (16 pixels, n >= 1) from d (the frame buffer), the
! pixels' row-byte numbers from map (one more is read, not used), the
! bytes from src (the row, 186 bytes). Big-endian: pixel 4i at the top
! byte of long i.
!
! The row bytes are colours 1..65 (tools/make_data.py jp_picture): the
! byte loads' sign extension leaves them as they are, no extu needed.
! A load's value is used two instructions later at the earliest (SH-2
! load-use stall); the next long's first map entry is loaded at the end
! of a long.
!
! Registers: r4 d, r5 src, r6 map, r7 count (groups of 4 longs), r0 map
! entry, r1 the long, r2 a pixel.

	.section .data.ramcode,"awx",@progbits
	.align	2

	.macro	LONG	k
	mov.b	@(r0,r5),r1		! pixel 0
	mov.w	@r6+,r0
	shll8	r1
	mov.b	@(r0,r5),r2		! pixel 1
	mov.w	@r6+,r0
	or	r2,r1
	mov.b	@(r0,r5),r2		! pixel 2
	shll8	r1
	mov.w	@r6+,r0
	or	r2,r1
	mov.b	@(r0,r5),r2		! pixel 3
	shll8	r1
	mov.w	@r6+,r0			! the next long's pixel 0
	or	r2,r1
	mov.l	r1,@(\k,r4)
	.endm

	.global	_jp_line_asm
_jp_line_asm:
	mov.w	@r6+,r0
1:
	LONG	0
	LONG	4
	LONG	8
	dt	r7
	LONG	12
	bf.s	1b
	add	#16,r4
	rts
	nop
