# A red and a blue black level for each film mode of the GF1 (firmware 1.22), for photos: what tints the shadows apart from the
# highlights. FUN_7bca8912 sets the black level of a photo, one value for all four sensor channels (registers 0x9C001840 to
# 46: green, blue, red, green on this camera). Its four stores, 0x7BCA892E to 0x7BCA893A, become a jump to `new`, which does
# the same and adds the film mode's two offsets to red and blue.
#
# `new` sits in a test routine (FUN_7bca9351, from 0x7BCA94DD) that runs only with two test settings that are 0 in
# Panasonic's file. The jump in front of it takes the test routine past this code, should it ever run.
#
# In: d0 = the level, 0 for some photos (very likely long exposure noise reduction), which stays 0. Free: d0 d1 a0 a1.
# lumixfw/patch.py holds the assembled bytes; tests/gf1/test_gf1_levels.py compares them and runs both versions in the
# simulator. ld --defsym gives back (0x7BCA893A) and skip (0x7BCA95B6).
	.section .hook,"ax"
	jmp	new

	.section .new,"ax"
	jmp	skip
new:	movhu	d0,(4,sp)
	movhu	d0,(6,sp)
	movhu	d0,(8,sp)
	movhu	d0,(10,sp)
	cmp	0,d0
	beq	out
	movbu	(0x74276bc8),d1		# shooting mode: My Color has colours of its own
	cmp	0x44,d1
	beq	out
	movbu	(0x74276e4e),d1		# film mode
	cmp	8,d1
	bhi	out
	asl2	d1
	mov	table,a0
	add	d1,a0
	movhu	(a0),d1
	add	d0,d1
	movhu	d1,(8,sp)		# red
	movhu	(2,a0),d1
	add	d0,d1
	movhu	d1,(6,sp)		# blue
out:	jmp	back
	nop				# the table must start at an even address
table:					# 9 modes x red, blue, signed 16 bits: patch.py adds them
