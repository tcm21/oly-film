/* Calls Panasonic's FUN_7bc79f4e (a copy at another address) and the changed one with the registers a CALL there
   saves, and checks that they come back. */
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
	mov	0x55667788,a2
	mov	0x99aabbcc,a3
	mov	_R,a0
	mov	_B,a1
	mov	(_P),d0
	call	\target,[d2,a2,a3],36
	clr	d0
	cmp	0x11223344,d2
	bne	1f
	cmp	0x55667788,a2
	bne	1f
	cmp	0x99aabbcc,a3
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
	.section .tabs,"a"
	.incbin "tabs.bin"
