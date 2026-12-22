/* harness.c's entry on the loader task's own stack, and the firmware functions memcheck calls. */
	.section .fw.OlyTaskSleep,"ax"
	add	-12,sp
	call	_mock_sleep,[],0
	add	12,sp
	ret	[d2],8

	.section .fw.fat_save_file,"ax"
	movm	[d2],(sp)
	mov	a0,d0
	add	-12,sp
	call	_mock_save,[],0
	add	12,sp
	movm	(sp),[d2]
	ret	[],4

	.section .fw.dcache_purge_all,"ax"
	ret	[d2],8

	.section .fw.irq_mask,"ax"
	mov	0,d0
	retf	[],0
	.section .fw.irq_mask_restore,"ax"
	retf	[],0

	.section .fw.key_state,"ax"
	mov	1,d0			/* no cable */
	ret	[d2,d3],12

	.text
	.global	_sim_start
_sim_start:
	mov	0x6f501fc0,a0		/* a little under the top 0x6F502000, as in the loader's task */
	mov	a0,sp
	add	-12,sp
	call	_harness_main,[],0
	mov	91,d1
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
