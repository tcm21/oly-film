/* A pretend card for the GF1's card code: in place of Panasonic's open, read and close, which CALL enters with these register lists.
   And `texts`, which compares the changed text function with a copy of Panasonic's. */
	.section .text.first,"ax"
	jmp	open
	.balign	16
	jmp	read
	.balign	16
	jmp	close
	.balign	16
	jmp	texts
open:	mov	a0,d0
	mov	a1,d1
	calls	_fake_open
	mov	d0,a0
	ret	[d2,d3,a2],24
read:	mov	d0,(8,sp)
	mov	a1,d1
	mov	a0,d0
	mov	(8,sp),a0
	mov	a0,(_wanted)
	calls	_fake_read
	ret	[a2],20
close:	mov	a0,d0
	calls	_fake_close
	ret	[d2],8
texts:	add	-8,sp
	calls	_compare_texts
	add	8,sp
	ret	[],0
	.global	_new_text, _old_text
_new_text:
	add	-8,sp
	call	new_place,[d2],4
	add	8,sp
	rets
_old_text:
	add	-8,sp
	call	old_place,[d2],4
	add	8,sp
	rets
