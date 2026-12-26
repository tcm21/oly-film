/*
 * Mocks for the E-P2 runtime simulator test (test_ep2.c), placed at the E-P2 firmware addresses with
 * the jmp trick. The PSW and cache primitives are plain assembly; the others forward to C functions
 * c_<name> (test_ep2.c): they store A0, A1, D0, D1 and the entry SP in mreg[] and call the C
 * function with the GCC convention; its D0 is returned in D0 and A0. Each returns with the RET of
 * the firmware function (firmware.toml saves and frame).
 */
	.macro	MOCK name
	.section .fw.\name,"ax"
	jmp	_mock_\name
	.section .mock,"ax"
_mock_\name:
	.endm

	.macro	FORWARD name, frame, regs:vararg
	MOCK	\name
	mov	a0,(_mreg)
	mov	a1,(_mreg+4)
	mov	d0,(_mreg+8)
	mov	d1,(_mreg+12)
	mov	sp,a0
	mov	a0,(_mreg+16)
	add	-12,sp
	call	_c_\name,[],0
	add	12,sp
	mov	d0,a0
	ret	[\regs],\frame
	.endm

	.equ	IE, 0x800
	.equ	POWERON, 0x603e60a4
	.equ	LOAD, 0x6f4f0000
	.equ	STACK_TOP, 0x6f532000

/* unsigned psw_get(); retf [],0 */
	MOCK	psw_get
	mov	(_mock_psw),d0
	ret	[],0

/* void irq_disable_all(); retf [],0: clears IE, counts */
	MOCK	irq_disable_all
	mov	(_mock_psw),d1
	and	~IE,d1
	mov	d1,(_mock_psw)
	mov	(_mock_masks),d1
	add	1,d1
	mov	d1,(_mock_masks)
	ret	[],0

/* unsigned irq_mask(level@D0); retf [],0: returns the PSW, counts (IM is not modelled) */
	MOCK	irq_mask
	mov	(_mock_irq_masks),d1
	add	1,d1
	mov	d1,(_mock_irq_masks)
	mov	(_mock_psw),d0
	ret	[],0

/* void irq_mask_restore(psw@D0); retf [],0 */
	MOCK	irq_mask_restore
	mov	d0,(_mock_psw)
	ret	[],0

/* void dcache_purge_all(); ret [d2],8: counts */
	MOCK	dcache_purge_all
	mov	(_mock_purges),d1
	add	1,d1
	mov	d1,(_mock_purges)
	ret	[d2],8

	FORWARD	dbg_puts, 8, a2
	FORWARD	sprintf, 12
	FORWARD	camera_info_get, 12, d2,d3
	FORWARD	camera_setting_write, 12, d2,d3

/* camera_info_set with its real 5-byte relocate span (mov d1,a2; mov d0,d3; exthu d3; mov d3,d0), then the forward */
	.section .fw.camera_info_set,"ax"
	mov	d1,a2
	mov	d0,d3
	exthu	d3
	mov	d3,d0
	jmp	_mock_camera_info_set
	.section .fw.unused_camera_info_set,"ax"
	FORWARD	camera_info_set, 20, d2,d3,a2,a3
	FORWARD	OlyTaskSleep, 8, d2
	FORWARD	OlyTaskCreate, 28
	FORWARD	fat_load_file, 88, d2,a2,a3
	FORWARD	fat_save_file, 4
	FORWARD	fat_dir_op, 20, d2,d3,a2,a3
	FORWARD	fat_drive_info, 8, d2
	FORWARD	key_state, 12, d2,d3

/* void sim_write(buf@D0, len@D1): SYS_write to stdout (GDB simulator) */
	.section .mock,"ax"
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

/* Two boots the way the loader runs the payload (`calls (entry)`, D0 = load base, D1 = size): the
   first with the USB power-on factor (the runtime must skip plugin_main), the second a normal one
   that runs the scenarios. Exits with sim_exit_code. */
	.global	_sim_start
_sim_start:
	mov	STACK_TOP,a0
	mov	a0,sp
	mov	0x400,d0
	mov	d0,(POWERON)
	mov	LOAD,d0
	mov	0x1234,d1
	mov	_start,a0
	calls	(a0)
	clr	d0
	mov	d0,(POWERON)
	mov	LOAD,d0
	mov	0x1234,d1
	mov	_start,a0
	calls	(a0)
	mov	(_sim_exit_code),d1
	cmp	255,d1		/* the exit status is 8 bits: 256 and up would wrap */
	bls	1f
	mov	255,d1
1:	mov	1,d0
	syscall

/* img_curve_build at its real address with its real 5-byte relocate span (mov a1,(4,sp);
   mov (0x3c,a1),a2), then a stand-in body: the stock matrix sim_stock_mat (9 s16) to blk +0x38,
   the A2 the span loaded (IMG_PARAM) to blk +0xE0 (the stock curve pointer) and +0xE4 (left alone
   by the plugin: shows the relocated span ran), a sharpening word to +0x4C (coring 11,
   strength 37), sim_curve_calls++, D0 = 0, and the stock RET.
   A0 = blk, A1 = ctrl, D0 = work, as from the img_exec handlers (firmware.toml). */
	.macro	CURVE_STANDIN name
	.section .fw.\name,"ax"
	mov	a1,(4,sp)
	mov	(0x3c,a1),a2
	mov	d0,a1
	mov	(0x1c,a1),d0
	mov	d0,(_sim_local_seen)
	mov	(0x20,a1),d0
	mov	d0,(_sim_local_seen+4)
	mov	(0x24,a1),d0
	mov	d0,(_sim_local_seen+8)
	mov	_sim_stock_mat,a1
	mov	(a1),d0
	mov	d0,(0x38,a0)
	mov	(4,a1),d0
	mov	d0,(0x3c,a0)
	mov	(8,a1),d0
	mov	d0,(0x40,a0)
	mov	(12,a1),d0
	mov	d0,(0x44,a0)
	movhu	(16,a1),d0
	movhu	d0,(0x48,a0)
	mov	a2,(0xe0,a0)
	mov	a2,(0xe4,a0)
	mov	0x0025000b,d0
	mov	d0,(0x4c,a0)
	mov	(_sim_curve_calls),d0
	inc	d0
	mov	d0,(_sim_curve_calls)
	clr	d0
	ret	[d2,d3,a2,a3],0x1c
	.endm

	CURVE_STANDIN	img_curve_build
/* img_curve_build89 (modes 8/9): the same entry bytes, the same stand-in */
	CURVE_STANDIN	img_curve_build89

/* img_curve_upload at its real address with its real relocate span (mov (0x603f569c),a1), for the
   hook's install; the tests call fl_toning, not this. */
	.section .fw.img_curve_upload,"ax"
	mov	(0x603f569c),a1
	ret	[d2,d3,a2],12

/* img_exec and img_block_convert at their real addresses with their real relocate spans, for the hooks'
   install: tests/sim/filmgrain runs them. */
	.section .fw.img_exec,"ax"
	mov	a0,a2
	mov	(0x34,a2),d0
	btst	2,d0
	ret	[d2,a2],12
	.section .fw.img_block_convert,"ax"
	mov	a0,a2
	mov	a1,d2
	mov	0x10102,d0
	ret	[d2,a2,a3],16

/* fn_release at its real address with its real 5-byte relocate span (movm [d2],(sp); add -4,sp),
   then a stand-in body: sim_fn_calls++, D0 = 77, and the stock RET. Entered through a table, so it
   saves d2 itself. */
	.section .fw.fn_release,"ax"
	movm	[d2],(sp)
	add	-4,sp
	mov	(_sim_fn_calls),d0
	inc	d0
	mov	d0,(_sim_fn_calls)
	mov	77,d0
	ret	[d2],8

/* queue_send at its real address with its real 5-byte relocate span (mov d0,d2; mov d1,a1;
   mov 0,a2), then a stand-in body: sim_post = {queue (the span's D2), timeout (its A1), msg,
   calls}, D0 = 0x5a, and the stock RET. D0 = queue, D1 = timeout, A0 = msg. */
	.section .fw.queue_send,"ax"
	mov	d0,d2
	mov	d1,a1
	mov	0,a2
	mov	d2,(_sim_post)
	mov	a1,d0
	mov	d0,(_sim_post+4)
	mov	a0,(_sim_post+8)
	mov	(_sim_post+12),d0
	inc	d0
	mov	d0,(_sim_post+12)
	mov	0x5a,d0
	ret	[d2,d3,a2],16

/* The Fn press handler at its real address with its real 5-byte span (movm [d2],(sp);
   add -8,sp), then a stand-in body: sim_press = {A0, D0, calls}, D0 = 66, and the stock RET. */
	.section .fw.fn_press,"ax"
	movm	[d2],(sp)
	add	-8,sp
	mov	d0,(_sim_press+4)
	mov	a0,(_sim_press)
	mov	(_sim_press+8),d0
	inc	d0
	mov	d0,(_sim_press+8)
	mov	66,d0
	ret	[d2],12

/* nr_build at its real address with its real 5-byte relocate span (mov d0,d2; mov 0x20,a2;
   add d2,a2), then a stand-in body: every layer of the block gets threshold 0x100 and the shares
   48 and 16, D0 = 0x77, and the stock RET. A0 = block, A1 = ctrl, D0 = work. */
	.section .fw.nr_build,"ax"
	mov	d0,d2
	mov	0x20,a2
	add	d2,a2
	.irp	at, 72, 84, 96, 104, 116, 128, 136
	mov	0x100,d0
	movhu	d0,(\at,a0)
	mov	48,d0
	movbu	d0,(\at+2,a0)
	mov	16,d0
	movbu	d0,(\at+3,a0)
	.endr
	mov	0x77,d0
	ret	[d2,a2,a3],28

/* int call_nr_build(blk, ctrl, work): a CALL with the pass handler's operands; the callee's D0. */
	.section .mock,"ax"
	.global	_call_nr_build
_call_nr_build:
	movm	[d2,d3,a2,a3],(sp)
	add	-12,sp
	mov	d0,a0
	mov	d1,a1
	mov	(40,sp),d0
	call	fw_addr_nr_build,[d2,a2,a3],28
	add	12,sp
	movm	(sp),[d2,d3,a2,a3]
	rets

/* int call_queue_send(queue, timeout, msg): a CALL with the posters' operands ([d2,d3,a2],16) and
   sentinels in D2/D3/A2; the callee's D0, or 0xbad if they or SP did not come back unchanged. */
	.section .mock,"ax"
	.global	_call_queue_send
_call_queue_send:
	movm	[d2,d3,a2],(sp)
	add	-8,sp
	mov	(32,sp),a0
	mov	sp,a1
	mov	a1,(4,sp)
	mov	0x5a5a0002,d2
	mov	0x5a5a0003,d3
	mov	0x5a5a000a,a2
	call	fw_addr_queue_send,[d2,d3,a2],16
	cmp	0x5a5a0002,d2
	bne	1f
	cmp	0x5a5a0003,d3
	bne	1f
	cmp	0x5a5a000a,a2
	bne	1f
	mov	(4,sp),a1
	mov	sp,a0
	cmp	a1,a0
	bne	1f
	bra	2f
1:	mov	0xbad,d0
2:	add	8,sp
	movm	(sp),[d2,d3,a2]
	rets

/* int call_fn_press(entry, arg): A0 = entry, D0 = arg, as the state tables' dispatcher does. */
	.global	_call_fn_press
_call_fn_press:
	mov	d0,a0
	mov	d1,d0
	jmp	fw_addr_fn_press

/* int <name>(blk@D0, ctrl@D1, work@A0): CALLs <target> with the handlers' operands
   ([d2,d3,a2,a3],0x1c; A0 blk, A1 ctrl, D0 work) and sentinels in D2/D3/A2/A3; 0 if they and SP
   came back unchanged, else 0xbad. Entered with [d2,d3,a2,a3],0x18. call_<name> is the GCC entry:
   int call_<name>(void *blk, void *ctrl, unsigned int work), arg 3 to A0. */
	.macro	CURVE_CALLER name, target
	.section .mock,"ax"
_\name:
	mov	a0,(0,sp)
	mov	sp,a2
	mov	a2,(4,sp)
	mov	d1,a1
	mov	d0,a0
	mov	(0,sp),d0
	mov	0x5a5a0002,d2
	mov	0x5a5a0003,d3
	mov	0x5a5a000a,a2
	mov	0x5a5a000b,a3
	call	\target,[d2,d3,a2,a3],0x1c
	cmp	0x5a5a0002,d2
	bne	1f
	cmp	0x5a5a0003,d3
	bne	1f
	cmp	0x5a5a000a,a2
	bne	1f
	cmp	0x5a5a000b,a3
	bne	1f
	mov	(4,sp),a1
	mov	sp,a0
	cmp	a1,a0
	bne	1f
	clr	d0
	ret	[d2,d3,a2,a3],0x18
1:	mov	0xbad,d0
	ret	[d2,d3,a2,a3],0x18

	.global	_call_\name
_call_\name:
	add	-4,sp
	mov	(16,sp),a0
	call	_\name,[d2,d3,a2,a3],0x18
	ret	[],4
	.endm

	CURVE_CALLER	curve_caller, fw_addr_img_curve_build
	CURVE_CALLER	curve89_caller, fw_addr_img_curve_build89

/* The EXIF writer at its real address with its real 5-byte span (mov a0,(12,sp); mov 0x4949,d0),
   then a stand-in body: it notes the record and the first 16 bytes of its ImageDescription, counts
   the calls, and copies all 32 bytes to sim_exif_text. */
	.section .fw.exif_serialize,"ax"
	.byte	0x43, 0x0c, 0x2c, 0x49, 0x49
	mov	a0,(_sim_exif)
	mov	a0,a2
	add	0x568,a2
	mov	(a2),d0
	mov	d0,(_sim_exif+4)
	mov	(12,a2),d0
	mov	d0,(_sim_exif+8)
	mov	(_sim_exif+12),d0
	inc	d0
	mov	d0,(_sim_exif+12)
	mov	_sim_exif_text,a3
	mov	8,d1
1:	mov	(a2),d0
	mov	d0,(a3)
	add	4,a2
	add	4,a3
	add	-1,d1
	bne	1b
	ret	[d2,d3,a2,a3],36
