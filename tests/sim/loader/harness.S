/* GDB-simulator harness for the pinned E-P2 loader bytes (cameras/ep2/loader/flash.toml), run by
   tests/test_flashboot.py.

   _sim_start plays USTART1: it CALLs the hook (followed by `ret [d2],8`) with canaries in D2/D3/A2/A3,
   checks that they and SP survive and that OlyTaskCreate was called once, then enters the task the
   way the kernel would (SP = stack base + size, jump to the entry). OlyTaskSelfEnd (the end of the
   loader task) calls sim_finish (check.c) and exits with its result.

   Each mock reads its arguments where the firmware function does (README), records them in check.c's
   globals and returns with the firmware function's own RET. A mock clobbers D0/D1/A0/A1/MDR and
   every register its CALL saves, but not the others: a RET with an empty list restores nothing.
   The card is mounted (fat_mounted[0] = 1) during OlyTaskSleep number scn_mount_after (0: from the
   start). fat_load_file copies scn_file in whole 512-byte sectors (the rest of the last sector is
   0xEE) to the cached alias of its buffer, or fails as the firmware does: 0xE0C if the card is not
   mounted, the file is missing or larger than the maximum; scn_load_error if set (a read error). */

	.macro	MOCK name
	.section .fw.\name,"ax"
	jmp	_mock_\name
	.text
_mock_\name:
	.endm

	.macro	SCRATCH			/* clobber D1, A1, MDR */
	mov	0xdead0001,d1
	mov	d1,mdr
	mov	0xdead0002,a1
	.endm

	.macro	COUNT var
	mov	(\var),d0
	inc	d0
	mov	d0,(\var)
	.endm

	.macro	EXIT code
	mov	\code,d1
	mov	1,d0			/* SYS_exit(d1), GDB simulator only */
	syscall
	.endm

	.equ	USR1_SP, 0x6f6fe000
	.equ	MOUNTED, 0x60415cf8	/* fat_mounted[0] */
	.equ	PSW_MARK, 0x00000a5c	/* "previous PSW" returned by the irq_mask mock */

	.text
	.global	_sim_start
_sim_start:
	mov	USR1_SP,a0
	mov	a0,sp
	mov	0x5eed0d02,d2
	mov	0x5eed0d03,d3
	mov	0x5eed0a02,a2
	mov	0x5eed0a03,a3
	mov	(_scn_mount_after),d0
	cmp	0,d0
	bne	3f
	mov	1,d0			/* card mounted from the start */
	mov	MOUNTED,a0
	movhu	d0,(a0)
3:	call	_usr1_tail,[d2],8
	mov	d0,(_spawn_d0)
	cmp	0x5eed0d02,d2
	bne	1f
	cmp	0x5eed0d03,d3
	bne	1f
	cmp	0x5eed0a02,a2
	bne	1f
	cmp	0x5eed0a03,a3
	bne	1f
	mov	sp,a0
	cmp	USR1_SP,a0
	bne	1f
	mov	(_create_count),d0
	cmp	1,d0
	bne	2f
	mov	(_create_base),d0
	mov	(_create_size),d1
	add	d1,d0
	mov	d0,a0
	mov	a0,sp
	mov	(_create_entry),a0
	jmp	(a0)
1:	EXIT	101			/* the hook clobbered a callee-saved register or SP */
2:	EXIT	102			/* OlyTaskCreate not called exactly once */

/* OlyTaskCreate(mode@D0, exinf@D1, entry@A0, base@A1, prio u16@(4,SP), size@(8,SP)) = id;
   ret [],0x1c, so the caller's (4,SP) is (0x20,SP) here */
	MOCK	OlyTaskCreate
	mov	d0,(_create_mode)
	mov	d1,(_create_exinf)
	mov	a0,(_create_entry)
	mov	a1,(_create_base)
	movhu	(0x20,sp),d0
	mov	d0,(_create_prio)
	mov	(0x24,sp),d0
	mov	d0,(_create_size)
	COUNT	_create_count
	SCRATCH
	mov	0xdead0004,a0
	mov	0x6a,d0			/* a task ID above the 105 static tasks */
	ret	[],0x1c

/* OlyTaskSelfEnd(); ret [],8. Only the loader task calls it here: check the records and exit. */
	MOCK	OlyTaskSelfEnd
	COUNT	_selfend_count
	call	_sim_finish,[],0	/* GCC code: empty register list and frame */
	mov	d0,d1
	mov	1,d0
	syscall

/* int OlyTaskSleep(ticks@D0); ret [d2],8 */
	MOCK	OlyTaskSleep
	mov	d0,(_sleep_ticks)
	cmp	100,d0
	bne	1f
	COUNT	_sleep_100
	bra	2f
1:	cmp	500,d0
	bne	1f
	COUNT	_sleep_500
	bra	2f
1:	COUNT	_sleep_other
2:	COUNT	_sleep_count
	cmp	1000,d0
	bls	1f
	EXIT	103			/* runaway sleep loop */
1:	mov	(_scn_mount_after),d1
	cmp	d1,d0
	bne	1f
	mov	1,d1			/* the mount completes during this sleep */
	mov	MOUNTED,a0
	movhu	d1,(a0)
1:	mov	0xdead0d02,d2
	SCRATCH
	mov	0xdead0004,a0
	clr	d0
	ret	[d2],8

/* int fat_load_file(req@A0) -> D0; ret [d2,a2,a3],0x58. Request: +0 u16 drive, +4 dir, +8 name,
   +0xC buffer, +0x10 max size; out +0x20 file size. */
	MOCK	fat_load_file
	mov	a0,(_load_req)
	COUNT	_load_count
	mov	(_sleep_count),d0
	mov	d0,(_load_after_sleeps)
	mov	MOUNTED,a1
	movhu	(a1),d0
	mov	d0,(_load_mounted)
	mov	(_load_req),a2		/* copy the request as the loader built it */
	mov	_load_req_copy,a1
	mov	11,d1
1:	mov	(a2),d0
	mov	d0,(a1)
	inc4	a2
	inc4	a1
	add	-1,d1
	bne	1b
	mov	(_load_req),a2
	mov	(_load_mounted),d0
	cmp	0,d0
	beq	9f			/* not mounted: the directory search fails */
	mov	(_scn_file_present),d0
	cmp	0,d0
	beq	9f
	mov	(_scn_file_len),d0
	mov	(0x10,a2),d1
	cmp	d1,d0
	bhi	9f			/* larger than the maximum */
	mov	d0,(0x20,a2)		/* file size */
	mov	(_scn_load_error),d0
	cmp	0,d0
	bne	8f
	mov	(0xc,a2),d0		/* cached alias of the buffer: the simulator has one alias */
	and	0x3fffffff,d0
	or	0x40000000,d0
	mov	d0,a0
	mov	_scn_file,a1
	mov	(_scn_file_len),d0
	cmp	0,d0
	beq	3f
2:	movbu	(a1),d1
	movbu	d1,(a0)
	inc	a0
	inc	a1
	add	-1,d0
	bne	2b
3:	mov	a0,d0			/* fill the rest of the last sector */
	and	0x1ff,d0
	beq	4f
	mov	0xee,d1
	movbu	d1,(a0)
	inc	a0
	bra	3b
4:	clr	d0
	bra	7f
8:	bra	7f			/* D0 = scn_load_error */
9:	mov	0xe0c,d0
7:	mov	d0,(_load_result)
	mov	0xdead0d02,d2
	mov	0xdead0a02,a2
	mov	0xdead0a03,a3
	SCRATCH
	mov	0xdead0004,a0
	mov	(_load_result),d0
	ret	[d2,a2,a3],0x58

/* void flash_copy(len@D0, mode@D1, dst@A0 uncached, src@A1 flash); ret [d2,a2],76. Copies scn_flash
   to the cached alias of dst. */
	MOCK	flash_copy
	mov	d0,(_copy_len)
	mov	d1,(_copy_mode)
	mov	a0,(_copy_dst)
	mov	a1,(_copy_src)
	COUNT	_copy_count
	mov	(_create_count),d0
	mov	d0,(_copy_after_create)
	mov	(_copy_dst),d0
	and	0x3fffffff,d0
	or	0x40000000,d0
	mov	d0,a0
	mov	_scn_flash,a1
	mov	(_scn_flash_len),d0
2:	movbu	(a1),d1
	movbu	d1,(a0)
	inc	a0
	inc	a1
	add	-1,d0
	bne	2b
	mov	0xdead0d02,d2
	mov	0xdead0a02,a2
	SCRATCH
	mov	0xdead0004,a0
	mov	0xdead0003,d0
	ret	[d2,a2],76

/* int irq_mask(level@D0) -> previous PSW; ret [],0 */
	MOCK	irq_mask
	mov	d0,(_mask_level)
	COUNT	_mask_count
	mov	1,d0
	mov	d0,(_masked)
	SCRATCH
	mov	0xdead0004,a0
	mov	PSW_MARK,d0
	ret	[],0

/* void irq_restore(psw@D0); ret [],0 */
	MOCK	irq_restore
	mov	d0,(_restore_psw)
	COUNT	_restore_count
	clr	d0
	mov	d0,(_masked)
	SCRATCH
	mov	0xdead0004,a0
	mov	0xdead0003,d0
	ret	[],0

/* void dcache_purge_all(); ret [d2],8 */
	MOCK	dcache_purge_all
	COUNT	_purge_count
	mov	(_masked),d0
	mov	d0,(_purge_masked)
	mov	(_load_count),d0
	mov	d0,(_purge_after_loads)
	mov	0xdead0d02,d2
	SCRATCH
	mov	0xdead0003,d0
	mov	0xdead0004,a0
	ret	[d2],8

/* dbg_puts_hex(msg@A0, value@D0); ret [d2,a2],24 */
	MOCK	dbg_puts_hex
	mov	a0,(_status_msg)
	mov	d0,(_status)
	COUNT	_status_count
	mov	0xdead0d02,d2
	mov	0xdead0a02,a2
	SCRATCH
	mov	0xdead0003,d0
	mov	0xdead0004,a0
	ret	[d2,a2],24
