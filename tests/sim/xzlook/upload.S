/* The curve upload for harness.c: the stand-in at its address, and the camera's CALL (0x6ED37321). The rest is colourprobe's
   entry.S. */

	/* A0 = ctrl */
	.section .fw.img_curve_upload,"ax"
	mov	(0x608715f0),a1		/* the instruction the hook moves */
	mov	a1,(_got_curve)
	mov	a0,d0
	add	-12,sp
	call	_stock_upload,[],0
	add	12,sp
	mov	0x11223344,d1		/* scratch */
	mov	0x66,d0
	ret	[d2,d3,a2],0x10

	.text
	/* unsigned harness_upload(ctrl) */
	.global	_harness_upload
_harness_upload:
	movm	[d2,d3,a2,a3],(sp)
	add	-4,sp
	mov	d0,a0
	mov	0x5eed0d02,d2
	mov	0x5eed0d03,d3
	mov	0x5eed0a02,a2
	mov	0x5eed0a03,a3
	call	fw_addr_img_curve_upload,[d2,d3,a2],0x10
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
9:	mov	89,d1
	mov	1,d0
	syscall
