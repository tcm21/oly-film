/* harness.c's entry, and stand-ins at the real addresses of the firmware functions preview.c calls, each with
   the register list and frame of the camera's; the registers the CALL saves are overwritten, as the camera may. */

	.macro	trash2
	mov	0x5eedbad2,d2
	.endm
	.macro	trash23
	mov	0x5eedbad2,d2
	mov	0x5eedbad3,d3
	.endm
	.macro	trash2a
	mov	0x5eedbad2,d2
	mov	d2,a2
	mov	d2,a3
	.endm

	/* arguments stay in D0 and D1; 12 bytes, for C keeps them above its return address */
	.macro	stub name, saves:vararg
	.section .fw.\name,"ax"
	\saves
	add	-12,sp
	call	_mock_\name,[],0
	add	12,sp
	.endm
	/* one argument, in A0 */
	.macro	stuba name, saves:vararg
	.section .fw.\name,"ax"
	\saves
	mov	a0,d0
	add	-12,sp
	call	_mock_\name,[],0
	add	12,sp
	.endm

	stub	raw_frame_take, trash2
	ret	[d2],8
	stub	raw_frame_give, trash2
	ret	[d2],0x1c
	stub	play_file
	mov	d0,a0			/* the camera's comes in A0 */
	mov	0x5eedbad0,d0
	ret	[],4
	stuba	play_file_check
	ret	[],0
	stub	play_number
	ret	[],0
	stuba	raw_load, trash2a
	ret	[d2,a2,a3],0x10
	.section .fw.image_buffer_add,"ax"	/* A0, D0 */
	trash2a
	mov	d0,d1
	mov	a0,d0
	add	-12,sp
	call	_mock_image_buffer_add,[],0
	add	12,sp
	ret	[d2,a2,a3],0x18
	stub	image_buffer_remove, trash2
	ret	[d2],0x10
	stuba	raw_develop, trash2a
	ret	[d2,a2,a3],0x10
	stuba	image_turn, trash2a
	ret	[d2,d3,a2,a3],0x30
	.section .fw.image_convert,"ax"		/* A0, A1, D0, D1: all to C, by the stack */
	mov	0x5eedbad2,d2
	mov	d2,a2
	add	-20,sp
	mov	d0,(12,sp)
	mov	d1,(16,sp)
	mov	a0,d0
	mov	a1,d1
	call	_mock_image_convert,[],0
	add	20,sp
	ret	[d2,a2],0x24
	stub	sem_wait, trash23
	ret	[d2,d3],12
	stub	sem_signal, trash23
	ret	[d2,d3],12
	.section .fw.jpeg_heap_find,"ax"
	trash2a
	mov	d2,d3
	add	-12,sp
	call	_mock_jpeg_heap_find,[],0
	add	12,sp
	ret	[d2,d3,a2,a3],0x70
	stub	jpeg_heap_free, trash2
	ret	[d2],8
	stub	camera_info_get, trash23
	ret	[d2,d3],12
	stub	key_state, trash23		/* no USB cable */
	ret	[d2,d3],12
	stub	dcache_purge_all, trash2
	ret	[d2],8

	/* oly_irq_save and what a log call reaches before the log is started */
	.irp	name, psw_get, irq_disable_all, irq_mask, irq_mask_restore
	.section .fw.\name,"ax"
	mov	0,d0
	retf	[],0
	.endr

	.text
	.global	_sim_start
_sim_start:
	mov	0x6f6fe000,a0
	mov	a0,sp
	add	-12,sp
	call	_harness_main,[],0
	mov	91,d1		/* it exits itself */
	mov	1,d0
	syscall
