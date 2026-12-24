/* harness.c's entry, the camera's main code at its address (main.bin: cut out by the test), its CALLs into it, and what takes
   the place of the functions that need more of the camera. */
	.section .fw.main,"awx"
	.incbin	"main.bin"

	.text
	.global	_sim_start
_sim_start:
	mov	0x6f6fe000,a0
	mov	a0,sp
	add	-12,sp
	call	_harness_main,[],0
	mov	91,d1
	mov	1,d0
	syscall

	/* unsigned call_x(const uint32_t *r): r = a0, a1, d0, d1, then three words for the stack. The camera's own CALLs name
	   these registers and frames; camera_x is an address the test gives the linker. */
	.macro	fwcall name, regs:vararg
	.global	_call_\name
_call_\name:
	movm	[d2,d3,a2,a3],(sp)
	add	-20,sp
	mov	d0,a2
	mov	(16,a2),d0
	mov	d0,(4,sp)
	mov	(20,a2),d0
	mov	d0,(8,sp)
	mov	(24,a2),d0
	mov	d0,(12,sp)
	mov	(0,a2),a0
	mov	(4,a2),a1
	mov	(8,a2),d0
	mov	(12,a2),d1
	mov	0x5eed0d02,d2
	mov	0x5eed0d03,d3
	mov	0x5eed0a02,a2
	mov	0x5eed0a03,a3
	call	camera_\name,\regs
	cmp	0x5eed0d02,d2
	bne	9f
	cmp	0x5eed0d03,d3
	bne	9f
	cmp	0x5eed0a02,a2
	bne	9f
	cmp	0x5eed0a03,a3
	bne	9f
	add	20,sp
	movm	(sp),[d2,d3,a2,a3]
	ret	[],0
9:	mov	89,d1
	mov	1,d0
	syscall
	.endm

	fwcall	find, [d2], 4
	fwcall	page, [d2,d3,a2,a3], 0xf0
	fwcall	open, [d2,d3,a2,a3], 0x5c
	fwcall	keep, [], 8
	fwcall	restore, [d2,d3,a2], 0x14
	fwcall	step, [d2,d3,a2,a3], 0x28
	fwcall	move, [d2,d3,a2,a3], 0xe0
	fwcall	rows, [d2,d3,a2,a3], 0x10
	fwcall	values, [d2,d3,a2,a3], 0x34
	fwcall	label, [d2,a2,a3], 0x10

	/* the message store: (A0 = to, D0 = id, D1 = size) and (A0 = from, D0 = id, D1 = size) */
	.global	_stub_load, _stub_store, _stub_string
_stub_load:
	add	-20,sp
	mov	d1,(12,sp)
	mov	d0,d1
	mov	a0,d0
	call	_store_load,[],0
	add	20,sp
	ret	[],4
_stub_store:
	add	-20,sp
	mov	d1,(12,sp)
	mov	d0,d1
	mov	a0,d0
	call	_store_store,[],0
	add	20,sp
	ret	[d2,a2],0x10
	/* a string on a label: note where it is, as the camera keeps its copy */
_stub_string:
	mov	a1,(0x9c,a0)
	mov	1,d0
	ret	[d2,d3,a2,a3],0x18

	/* the settings object: get gives 0, the rest 1 */
	.global	_object_get, _object_one
_object_get:
	clr	d0
	mov	d0,(a1)
	rets
	/* its "may be changed", at the camera's address: every setting but one, and the object has to be the first argument */
	.global	_object_may
_object_may:
	exthu	d0
	cmp	0xe0,d0
	beq	1f
	mov	(a0),a1
	cmp	0x6f43866c,a1
	bne	1f
	mov	1,d0
	rets
1:	clr	d0
	rets
_object_one:
	mov	1,d0
	rets
