# A red and a blue gain for each film mode of the GF1 (firmware 1.22), in place of 0x7BC79F75 to 0x7BC7A03D in
# FUN_7bc79f4e, which has the last word on the white balance gains, for every setting, in live view and photos. The first
# part does what the replaced code did: the camera's white balance adjustment and bracket, as two factors (256 is 1) at
# 16 and 18(sp). The rest multiplies them by the film mode's two bytes (128 is 1).
#
# In: d0 = 1 for a photo, 0 for live view. Free: d0 d1 a0 a1, and d2 a2 a3, which the caller's CALL saves.
# lumixfw/patch.py holds the assembled bytes (GAINS_CODE); tests/gf1/test_gf1_gains.py compares them and runs both versions
# in the simulator. Addresses not given here are ld --defsym's: out 0x7BC7A03D, bracket 0x7BC79F2F, steps 0x7BC7A056.
	.section .new,"ax"
	mov	(0x7428749c),a2		# picture settings
	movhu	(8,a2),d1
	movbu	d1,(12,sp)
	movhu	(10,a2),d1
	movbu	d1,(13,sp)
	cmp	1,d0
	bne	go
	movbu	(13,a2),d1		# white balance bracket: 1-3 second axis, 4-6 first
	cmp	0,d1
	beq	go
	cmp	6,d1
	bhi	go
	mov	sp,a3
	add	13,a3
	cmp	3,d1
	bls	do
	add	-3,d1
	add	-1,a3
do:	movbu	(a3),d0
	extb	d0
	call	bracket,[d2],4
	movbu	d0,(a3)
go:	mov	sp,a0
	add	16,a0
	mov	a0,d0
	mov	sp,a1
	add	18,a1
	mov	a1,d1
	mov	sp,a0
	add	12,a0
	mov	sp,a1
	add	13,a1
	call	steps,[d2,a2,a3],12
	movbu	(12,sp),d0
	movbu	d0,(0x74275e3b)
	movbu	(13,sp),d0
	movbu	d0,(0x74275e3c)
	movbu	(0x1e,a2),d0		# film mode
	cmp	8,d0
	bhi	out
	add	d0,d0
	mov	table,a0
	add	d0,a0
	movbu	(a0),d1
	movhu	(16,sp),d0
	mul	d1,d0
	lsr	7,d0
	movhu	d0,(16,sp)
	movbu	(1,a0),d1
	movhu	(18,sp),d0
	mul	d1,d0
	lsr	7,d0
	movhu	d0,(18,sp)
	bra	out
table:					# 9 modes x red, blue: patch.py adds them
