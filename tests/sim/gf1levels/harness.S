/* Calls Panasonic's FUN_7bca8912 (a copy at another address) and the changed one with the registers a CALL there must not
   change, and checks that they come back, the stack pointer too. d0: the photo's settings. */
	.text
	.global _start
_start:	mov	0x74700000,a0
	mov	a0,sp
	add	-32,sp
	call	_main,[],0
	mov	d0,d1
	mov	1,d0
	syscall
	.macro	runner name, target
	.global	\name
\name:	movm	[d2,d3,a2,a3],(sp)
	add	-32,sp
	mov	0x11223344,d2
	mov	0x55667788,d3
	mov	0x99aabbcc,a2
	mov	sp,a3
	mov	_set,a0
	call	\target,[],12
	clr	d0
	cmp	0x11223344,d2
	bne	1f
	cmp	0x55667788,d3
	bne	1f
	cmp	0x99aabbcc,a2
	bne	1f
	mov	sp,a0
	cmp	a0,a3
	bne	1f
	mov	1,d0
1:	add	32,sp
	movm	(sp),[d2,d3,a2,a3]
	rets
	.endm
	runner _old, fwold
	runner _new, fwnew
	.section .fwnew,"ax"
	.incbin "patched.bin"
	.section .fwold,"ax"
	.incbin "stock.bin"
