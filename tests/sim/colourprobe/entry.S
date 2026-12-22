/* harness.c's entry, its calls as the XZ-1 firmware makes them, and the stand-ins at the two hooked addresses. The
   caller fills the registers, the one the CALL does not save too, and checks them: a failure exits 90. */

	/* D0 = work, A0 = block, A1 = ctrl, as the camera's builders take them */
	.macro	standin name, frame, number
	.section .fw.\name,"ax"
	mov	a1,(4,sp)		/* the two instructions the hook moves */
	mov	(0x3c,a1),a2
	mov	a0,(_got_blk)
	mov	a1,(_got_ctrl)
	mov	a2,(_got_param)
	mov	d0,(_got_work)
	mov	\number,d0
	add	-12,sp
	call	_stock_build,[],0
	add	12,sp
	mov	0x11223344,d1		/* scratch */
	mov	0x55,d0
	ret	[d2,a2,a3],\frame
	.endm

	standin	img_curve_build, 0x20, 1
	standin	img_curve_build89, 0x18, 2

	/* what a log call reaches */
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

	/* unsigned harness_x(blk, ctrl), the work block in call_work */
	.macro	caller label, name, frame
	.global	_\label
_\label:
	movm	[d2,d3,a2,a3],(sp)
	add	-4,sp
	mov	d0,a0
	mov	d1,a1
	mov	0x5eed0d02,d2
	mov	0x5eed0d03,d3
	mov	0x5eed0a02,a2
	mov	0x5eed0a03,a3
	mov	(_call_work),d0
	call	fw_addr_\name,[d2,a2,a3],\frame
	cmp	0x5eed0d02,d2
	bne	9f
	cmp	0x5eed0d03,d3
	bne	9f
	cmp	0x5eed0a02,a2
	bne	9f
	cmp	0x5eed0a03,a3
	bne	9f
	add	4,sp
	movm	(sp),[d2,d3,a2,a3]
	ret	[],0
9:	mov	90,d1
	mov	1,d0
	syscall
	.endm

	caller	harness_still, img_curve_build, 0x20
	caller	harness_live, img_curve_build89, 0x18

	/* void sim_write(buf, len): to standard output */
	.global	_sim_write
_sim_write:
	add	-20,sp
	mov	d0,(12,sp)
	mov	d1,(16,sp)
	mov	1,d1
	mov	5,d0
	syscall
	add	20,sp
	ret	[],0
