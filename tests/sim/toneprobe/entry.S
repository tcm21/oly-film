/* harness.c's entry, its calls as the firmware makes them, and the stand-ins at the two hooked
   addresses. Each caller fills the registers the CALL saves and checks them; a failure exits 90. */

	.section .fw.img_curve_upload,"ax"
	mov	(0x603f569c),a1		/* the instruction the hook moves */
	mov	mdr,d2			/* retf returns through MDR */
	mov	a0,d0
	add	-4,sp			/* the CALL's 12 bytes are the three registers only */
	call	_stock_upload,[],0
	add	4,sp
	mov	d2,mdr
	mov	0x77,d0
	retf	[d2,d3,a2],12

	.section .fw.fn_release,"ax"
	movm	[d2],(sp)		/* the instructions the hook moves */
	add	-4,sp
	mov	0x66,d0
	ret	[d2],8

	/* what a log call reaches before the log is started */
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

	.global	_harness_upload
_harness_upload:
	movm	[d2,d3,a2,a3],(sp)
	add	-4,sp
	mov	0x5eed0d02,d2
	mov	0x5eed0d03,d3
	mov	0x5eed0a02,a2
	mov	0x5eed0a03,a3
	mov	d0,a0
	call	fw_addr_img_curve_upload,[d2,d3,a2],12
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

	.global	_harness_fn
_harness_fn:
	add	-4,sp
	call	fw_addr_fn_release,[],0
	add	4,sp
	ret	[],0
