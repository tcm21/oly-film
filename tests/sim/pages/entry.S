/* harness.c's entry, the camera's main code and text tables at their addresses (main.bin, en.bin and ja.bin: cut out by the
   test), its CALLs into the code, and what takes the place of the functions that need more of the camera. */
	.section .fw.main,"awx"
	.incbin	"main.bin"
	.section .fw.en,"aw"
	.incbin	"en.bin"
	.section .fw.ja,"aw"
	.incbin	"ja.bin"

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

	/* unsigned call_x(const uint32_t *r): r = a0, a1, d0, d1, then a word for the stack. The camera's own CALLs name
	   these registers and frames; camera_x is an address the test gives the linker. */
	.macro	fwcall name, regs:vararg
	.global	_call_\name
_call_\name:
	movm	[d2,d3,a2,a3],(sp)
	add	-20,sp
	mov	d0,a2
	mov	(16,a2),d0
	mov	d0,(4,sp)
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

	fwcall	settings, [], 0x30
	fwcall	lists, [d2,a2,a3], 12
	fwcall	copies, [], 4
	fwcall	page_run, [d2,d3,a2,a3], 0x28
	fwcall	page_enter, [], 4
	fwcall	page_note, [d2,d3,a2,a3], 0x18

	/* unsigned call_key(handler, app): as the menu calls what a state names for a key */
	.global	_call_key
_call_key:
	movm	[d2,d3,a2,a3],(sp)
	add	-20,sp
	mov	d0,a1
	mov	d1,a0
	calls	(a1)
	add	20,sp
	movm	(sp),[d2,d3,a2,a3]
	ret	[],0

	/* the camera draws element d1 at a place (FUN_6f3c6caf): harness.c notes which */
	.global	_stub_draw
_stub_draw:
	add	-12,sp
	call	_page_draws,[],0
	add	12,sp
	ret	[a2],12

	/* the keys while a page is open (FUN_6f401bd4): harness.c's */
	.global	_stub_keys
_stub_keys:
	add	-12,sp
	call	_page_keys,[],0
	add	12,sp
	ret	[d2,d3,a2,a3],0x14
