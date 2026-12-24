/* harness.c's entry, its call as the firmware makes it, and the stand-in at img_exec. The caller
   fills the registers the CALL saves and checks them; a failure exits 90. */

	.section .fw.img_exec,"ax"
	mov	a0,a2			/* the instructions the hook moves */
	mov	(0x34,a2),d0
	btst	2,d0
	mov	a2,d0
	add	-4,sp
	call	_stock_exec,[],0
	add	4,sp
	ret	[d2,a2],12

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

	.global	_harness_exec
_harness_exec:
	movm	[d2,d3,a2,a3],(sp)
	add	-4,sp
	mov	0x5eed0d02,d2
	mov	0x5eed0d03,d3
	mov	0x5eed0a02,a2
	mov	0x5eed0a03,a3
	mov	d0,a0
	call	fw_addr_img_exec,[d2,a2],12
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
