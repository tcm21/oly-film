/* plugin/nrskip in the GDB simulator, run by tests/test_nrskip.py: nr_build at its real address
   with its real 5-byte relocate span, then a stand-in body that records what it got. _sim_start
   patches the entry as installing the hook does, then CALLs it as the firmware does (a0 = block, a1 = ctrl,
   d0 = work block, [d2,a2,a3] saved), once per ucMode, with nrskip.on on and off, then five shots
   with nrskip.cycle on. The stand-in fills every layer of the block with the same values.
   Exit status: 0, or 10 * (case) + the failed check. */

	.macro	EXIT code
	mov	\code,d1
	mov	1,d0			/* SYS_exit(d1), GDB simulator only */
	syscall
	.endm

	.section .fw.nr_build,"ax"
	mov	d0,d2			/* the three instructions the hook moves */
	mov	0x20,a2
	add	d2,a2
	movbu	(a2),d0
	mov	d0,(_seen_code)
	mov	d2,(_seen_work)
	mov	a0,(_seen_blk)
	mov	a1,(_seen_ctrl)
	.irp	at, 72, 84, 96, 104, 116, 128, 136
	mov	0x100,d0		/* threshold */
	movhu	d0,(\at,a0)
	mov	48,d0			/* filtered share */
	movbu	d0,(\at+2,a0)
	mov	16,d0			/* original share */
	movbu	d0,(\at+3,a0)
	.endr
	mov	0x77,d0
	ret	[d2,a2,a3],28

	.section .bss
	.balign	4
_seen_code:	.zero 4
_seen_work:	.zero 4
_seen_blk:	.zero 4
_seen_ctrl:	.zero 4
_ctrl:		.zero 0x100
_work:		.zero 0x40
_blk:		.zero 352

	/* one layer: threshold, filtered and original share; the case number */
	.macro	LAYER at, threshold, filtered, original, n
	movhu	(_blk+\at),d0
	cmp	\threshold,d0
	bne	8f
	movbu	(_blk+\at+2),d0
	cmp	\filtered,d0
	bne	8f
	movbu	(_blk+\at+3),d0
	cmp	\original,d0
	beq	9f
8:	EXIT	10*\n+6
9:
	.endm

	/* 6: the block afterwards: the brightness set, then the colour set */
	.macro	BLOCK yt, yf, yo, ct, cf, co, n
	.irp	at, 72, 84, 96, 104
	LAYER	\at, \yt, \yf, \yo, \n
	.endr
	.irp	at, 116, 128, 136
	LAYER	\at, \ct, \cf, \co, \n
	.endr
	.endm

	.macro	SETOPT name, value
	mov	\value,d0
	mov	(_oly_cfg_\name+4),a0	/* the option's live value */
	mov	d0,(a0)
	.endm

	/* mode, nrskip.on, the code the builder must see, the case number */
	.macro	CASE mode, on, want, n
	SETOPT	nr_on, \on
	mov	\mode,d0
	movbu	d0,(_ctrl+0x9b)
	mov	0x15,d0			/* the camera's ucExpose */
	movbu	d0,(_work+0x20)
	mov	0x5eed0d02,d2
	mov	0x5eed0d03,d3
	mov	0x5eed0a02,a2
	mov	0x5eed0a03,a3
	mov	_blk,a0
	mov	_ctrl,a1
	mov	_work,d0
	call	fw_addr_nr_build,[d2,a2,a3],28
	cmp	0x77,d0			/* 1: the builder's return value */
	beq	1f
	EXIT	10*\n+1
1:	cmp	0x5eed0d02,d2		/* 2: the caller's registers */
	bne	2f
	cmp	0x5eed0d03,d3
	bne	2f
	cmp	0x5eed0a02,a2
	bne	2f
	cmp	0x5eed0a03,a3
	beq	3f
2:	EXIT	10*\n+2
3:	mov	(_seen_blk),d0		/* 3: the builder's arguments */
	cmp	_blk,d0
	bne	4f
	mov	(_seen_ctrl),d0
	cmp	_ctrl,d0
	bne	4f
	mov	(_seen_work),d0
	cmp	_work,d0
	beq	5f
4:	EXIT	10*\n+3
5:	mov	(_seen_code),d0		/* 4: the code the builder saw */
	cmp	\want,d0
	beq	6f
	EXIT	10*\n+4
6:	movbu	(_work+0x20),d0		/* 5: the camera's code is back */
	cmp	0x15,d0
	beq	7f
	EXIT	10*\n+5
7:
	.endm

	.text
	.global	_sim_start
_sim_start:
	mov	0x6f6fe000,a0
	mov	a0,sp
	/* what installing the hook writes: `jmp stub` over the entry */
	mov	(_oly_hook_nr_build+4),d0
	sub	fw_addr_nr_build,d0
	mov	fw_addr_nr_build,a0
	mov	0xdc,d1
	movbu	d1,(a0)
	.irp	i, 1, 2, 3, 4
	movbu	d0,(\i,a0)
	lsr	8,d0
	.endr
	CASE	0, 1, 0x4a, 1
	CASE	1, 1, 0x4a, 2
	CASE	4, 1, 0x15, 3
	CASE	5, 1, 0x15, 4
	CASE	1, 0, 0x15, 5
	BLOCK	0x100, 48, 16, 0x100, 48, 16, 5
	/* cycling: each shot is mode 1, mode 0, mode 4; nrskip.on is not read */
	SETOPT	nr_cycle, 1
	CASE	1, 1, 0x15, 6
	BLOCK	0x100, 48, 16, 0x100, 48, 16, 6
	CASE	0, 1, 0x15, 7
	BLOCK	0x100, 48, 16, 0x100, 48, 16, 7
	CASE	1, 1, 0x15, 8		/* variant 1: brightness at half */
	BLOCK	0x80, 24, 40, 0x100, 48, 16, 8
	CASE	0, 1, 0x15, 9
	BLOCK	0x80, 24, 40, 0x100, 48, 16, 9
	CASE	4, 1, 0x15, 10		/* the review pass is left alone */
	BLOCK	0x100, 48, 16, 0x100, 48, 16, 10
	CASE	0, 1, 0x15, 11		/* variant 2: brightness off */
	BLOCK	0, 0, 64, 0x100, 48, 16, 11
	CASE	0, 1, 0x15, 12		/* variant 3: colour off */
	BLOCK	0x100, 48, 16, 0, 0, 64, 12
	CASE	0, 0, 0x4a, 13		/* variant 4: the unit skipped */
	BLOCK	0x100, 48, 16, 0x100, 48, 16, 13
	CASE	0, 1, 0x15, 14		/* variant 0 again */
	BLOCK	0x100, 48, 16, 0x100, 48, 16, 14
	EXIT	0
