/* harness.c's entry, its call as the firmware makes it, and stand-ins at the real addresses of the
   firmware functions filmlook calls, each with the register list and frame of the camera's. The
   caller fills the registers the CALL saves and checks them; a failure exits 90. */

	.section .fw.img_exec,"ax"
	mov	a0,a2			/* the instructions the hook moves */
	mov	(0x34,a2),d0
	btst	2,d0
	mov	a2,d0
	add	-4,sp
	call	_stock_exec,[],0
	add	4,sp
	ret	[d2,a2],12

	.section .fw.img_pass,"ax"
	mov	0x5eedbad2,d2
	mov	0x5eedbad3,d3
	mov	d2,a2
	mov	d3,a3
	mov	a0,d0
	add	-8,sp
	call	_mock_img_pass,[],0
	add	8,sp
	ret	[d2,d3,a2,a3],0x1c
	.section .fw.dcache_purge_all,"ax"
	mov	0x5eedbad2,d2
	add	-4,sp
	call	_mock_purge,[],0
	add	4,sp
	ret	[d2],8

	.section .fw.img_block_convert,"ax"
	mov	a0,a2			/* the instructions the hook moves */
	mov	a1,d2
	mov	0x10102,d0
	mov	d0,(0x18,a2)
	mov	a2,d0
	mov	d2,d1
	add	-8,sp
	call	_stock_block,[],0
	add	8,sp
	ret	[d2,a2,a3],16

	/* arguments stay in D0 and D1; the saved registers are overwritten, as the camera may */
	.section .fw.sem_wait,"ax"
	mov	0x5eedbad2,d2
	mov	0x5eedbad3,d3
	add	-4,sp
	call	_mock_sem_wait,[],0
	add	4,sp
	ret	[d2,d3],12
	.section .fw.sem_signal,"ax"
	mov	0x5eedbad2,d2
	mov	0x5eedbad3,d3
	add	-4,sp
	call	_mock_sem_signal,[],0
	add	4,sp
	ret	[d2,d3],12
	.section .fw.jpeg_heap_find,"ax"
	mov	0x5eedbad2,d2
	mov	0x5eedbad3,d3
	mov	d2,a2
	mov	d3,a3
	add	-4,sp
	call	_mock_heap_find,[],0
	add	4,sp
	ret	[d2,d3,a2,a3],0x70
	.section .fw.jpeg_heap_free,"ax"
	mov	0x5eedbad2,d2
	add	-4,sp
	call	_mock_heap_free,[],0
	add	4,sp
	ret	[d2],8

	.section .fw.flash_read,"ax"	/* to A0, flash A1, bytes D0, mode D1: all to C, by the stack */
	mov	0x5eedbad2,d2
	mov	d2,a2
	add	-20,sp
	mov	d0,(12,sp)
	mov	d1,(16,sp)
	mov	a0,d0
	mov	a1,d1
	call	_mock_flash_read,[],0
	add	20,sp
	ret	[d2,a2],0x4c
	.section .fw.img_mix,"ax"
	mov	0x5eedbad2,d2
	mov	d2,a2
	mov	a0,d0
	add	-4,sp
	call	_mock_img_mix,[],0
	add	4,sp
	ret	[d2,a2],8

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

	.global	_harness_block		/* as FUN_6f1fce8a calls it */
_harness_block:
	movm	[d2,d3,a2,a3],(sp)
	add	-4,sp
	mov	d0,a0
	mov	d1,a1
	call	fw_addr_img_block_convert,[d2,a2,a3],16
	add	4,sp
	movm	(sp),[d2,d3,a2,a3]
	ret	[],0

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
