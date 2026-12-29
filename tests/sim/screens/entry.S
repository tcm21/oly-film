
	/* added to pages/entry.S by tests/ep2_screens.py */
	fwcall	gui_start, [], 4
	fwcall	screen, [d2,a2,a3], 32

	/* the drawing routine: its request (a0) is noted, nothing is drawn */
	.global	_stub_blit
_stub_blit:
	mov	a0,d0
	add	-12,sp
	call	_blit_note,[],0
	add	12,sp
	clr	d0
	ret	[],4

	/* the GUI's work memory: 1 KB from heap_at on for each call */
	.global	_stub_heap
_stub_heap:
	mov	(_heap_at),a0
	mov	a0,d0
	add	1024,d0
	mov	d0,(_heap_at)
	mov	a0,d0
	ret	[],4

	.global	_stub_area
_stub_area:
	mov	0xaed00000,a0
	mov	a0,d0
	ret	[],4
