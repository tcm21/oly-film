/* screens.c's entry and its ways into the camera's code and out of it. tests/xz1_screens.py adds the camera's memory, and for each
   camera function the harness calls a call_<address> with that function's registers and frame, which ends at _camera_back. */
	.text
	.global	_sim_start
_sim_start:
	mov	0x9bff0000,a0
	mov	a0,sp
	add	-12,sp
	call	_harness_main,[],0
	mov	91,d1
	mov	1,d0
	syscall

	/* uint32_t camera(uint32_t at, const uint32_t r[8]): r = a0, a1, d0, d1, then four words for the stack. at: a call_<address>, or
	   a function as the camera's object tables have it. Returns D0; A0 is in camera_a0. */
	.global	_camera, _camera_back
_camera:
	movm	[d2,d3,a2,a3],(sp)
	add	-40,sp
	mov	d1,a2
	mov	d0,a3
	mov	(16,a2),d0
	mov	d0,(4,sp)
	mov	(20,a2),d0
	mov	d0,(8,sp)
	mov	(24,a2),d0
	mov	d0,(12,sp)
	mov	(28,a2),d0
	mov	d0,(16,sp)
	mov	(0,a2),a0
	mov	(4,a2),a1
	mov	(8,a2),d0
	mov	(12,a2),d1
	cmp	_camera_calls,a3
	bcs	1f
	cmp	_camera_calls_end,a3
	bcc	1f
	jmp	(a3)
1:	calls	(a3)
_camera_back:
	mov	a0,(_camera_a0)
	add	40,sp
	movm	(sp),[d2,d3,a2,a3]
	rets

	/* A replaced function comes here from the code that replace() wrote for it: its registers are in stand_in_r, A1 is which one, and
	   stand_in_back is where the way back to the caller begins. */
	.global	_stand_in
_stand_in:
	add	-12,sp
	mov	a1,d0
	call	_stand_in_run,[],0
	add	12,sp
	mov	(_stand_in_back),a1
	mov	d0,a0
	jmp	(a1)
