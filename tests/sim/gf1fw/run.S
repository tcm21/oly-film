/* The GF1 firmware in the simulator, every part at the address where the camera has it: flash, the block copied to RAM at boot,
   the settings and the initialised data. run.c works through the steps that tests/gf1/fwsim.py wrote down. */
	.text
	.global	_start
_start:	mov	0x71f00000,a0
	mov	a0,sp
	add	-32,sp
	call	_main,[],0
	mov	42,d1
	mov	1,d0
	syscall

/* void put(const void *p, u32 n): to standard output */
	.global	_put
_put:	add	-24,sp
	mov	d0,(12,sp)
	mov	d1,(16,sp)
	mov	1,d1
	mov	5,d0
	syscall
	add	24,sp
	rets

/* void enter(struct regs *r): runs r->code, a CALL followed by a jump to _back. Registers in and out through r. Stack arguments
   start at (4,sp), as Panasonic's compiler has them. */
	.global	_enter, _back
_enter:	movm	[d2,d3,a2,a3],(sp)
	add	-96,sp
	mov	d0,a2
	mov	a2,(_now)
	mov	sp,a1
	add	4,a1
	mov	20,a0
	add	a2,a0
	mov	20,d1
1:	mov	(a0),d0
	mov	d0,(a1)
	add	4,a0
	add	4,a1
	add	-1,d1
	bne	1b
	mov	(16,a2),a3
	mov	(0,a2),d0
	mov	(4,a2),d1
	mov	(8,a2),a0
	mov	(12,a2),a1
	jmp	(a3)
_back:	mov	(_now),a2
	mov	d0,(0,a2)
	mov	a0,(8,a2)
	add	96,sp
	movm	(sp),[d2,d3,a2,a3]
	rets

/* A spied function is a jump to a copy of this. It notes which function it stands for, the registers and four words of stack, and
   returns a value. run.c fills in the three numbers, the function's own register list and its frame. */
	.global	_spy, _spy_at, _spy_stack, _spy_value, _spy_ret, _spy_end
_spy:	mov	a2,(_keep)
	mov	(_log_at),a2
	mov	d0,(4,a2)
	mov	d1,(8,a2)
	mov	a0,(12,a2)
	mov	a1,(16,a2)
_spy_at: mov	0x12345678,d0
	mov	d0,(0,a2)
_spy_stack: mov	(4,sp),d0
	mov	d0,(20,a2)
	mov	(8,sp),d0
	mov	d0,(24,a2)
	mov	(12,sp),d0
	mov	d0,(28,a2)
	mov	(16,sp),d0
	mov	d0,(32,a2)
	add	36,a2
	mov	a2,(_log_at)
	mov	(_keep),a2
_spy_value: mov	0x12345678,d0
	mov	d0,a0
_spy_ret: retf	[],0
_spy_end:

	.data
	.global	_log_at
_now:	.long	0
_keep:	.long	0
_log_at: .long	0

	.section .flash,"ax"
	.incbin "flash.bin"
	.section .ram,"ax"
	.incbin "ram.bin"
	.section .settings,"aw"
	.incbin "settings.bin"
	.section .data1,"aw"
	.incbin "data1.bin"
	.section .data2,"aw"
	.incbin "data2.bin"
	.section .steps,"a"
	.global	_steps
_steps:	.incbin	"steps.bin"
