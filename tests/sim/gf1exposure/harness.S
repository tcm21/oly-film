/* The part of FUN_7bc56c78 that picks the exposure index, Panasonic's at another address and the changed one. Each piece runs
   into a return, as the code after it is left out. */
	.text
	.global _start
_start:	mov	0x74700000,a0
	mov	a0,sp
	add	-32,sp
	call	_main,[],0
	mov	d0,d1
	mov	1,d0
	syscall
	.section .fwnew,"ax"
	.global	_new
_new:	.incbin "patched.bin"
	rets
	.section .fwold,"ax"
	.global	_old
_old:	.incbin "stock.bin"
	rets
