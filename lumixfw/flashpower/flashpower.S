# A set power for the GF1's built-in flash (firmware 1.22), picked with the rear dial on FORCED FLASH ON in the quick menu
# (docs/notes/gf1/22-flash-power.md). Panasonic's functions are named p_ADDRESS (link.ld): a bare number after CALL or JMP would be
# assembled as a distance. Each hook_* section goes over Panasonic's bytes.

	.equ	KEPT, 0x74003CA9	# free byte of the camera's settings: 1 full, 2 1/2, 3 1/4, 4 1/8, 5 1/16, 6 1/32, anything else as Panasonic meters (TTL)
	.equ	MOST, 6
	.equ	FLASH, 0x1d		# the menu's row
	.equ	FORCED, 2		# its value FORCED FLASH ON
	.equ	NAME, 0xfe		# the value's name
	.equ	SIGN, 0x2200		# our text: the sign of the rear dial, past MIN. SHTR SPEED's (shutter.S)
	.equ	WEAKEST, 99		# 1/32: 101 by the sum, but that came out 0.4 EV too bright (GF1 test 25)

# --- from Panasonic's code to ours

	.section .hook_up,"ax"			# the dial's two keys in the key table of FUN_4004be87, which goes from row to row
	.long	up
	.section .hook_down,"ax"
	.long	down
	.section .hook_text,"ax"		# FUN_4007db98
	jmp	text
	.section .hook_name,"ax"		# 0x4009893A, the last call of FUN_40098405: the value's name in the quick menu
	jmp	name_drawn
	.section .hook_power,"ax"		# 0x7BC93140 in FUN_7bc926fa: mov d0,d2 and movhu (0x740081ae),d0
	calls	power
	nop

	.text

# The menu has a style where the chosen row's values are open beside it, with the value's name (FUN_4004d85c gives 0). Only there, on
# FORCED FLASH ON, is this one step of the power. The other style and the recording information screen show no name to put the power in.
# After the last power comes the first again. The arrows go on to the other values and rows.
	.macro	step, by, last, first, panasonics
	movbu	(0x7412e7d8),d0			# as FUN_4004d85c: which of the two settings of the style counts
	cmp	1,d0
	bne	5f
	movbu	(0x7412fa4a),d0
	bra	6f
5:	movbu	(0x7412fa4b),d0
6:	cmp	0,d0
	beq	1f
	movhu	(0x7412f88a),d0
	cmp	FLASH,d0
	bne	1f
	movhu	(0x7412f88c),d0
	cmp	FORCED,d0
	bne	1f
	movbu	(KEPT),d0
	cmp	MOST,d0
	bls	7f
	clr	d0
7:	add	\by,d0
	cmp	\last+\by,d0
	bne	8f
	mov	\first,d0
8:	movbu	d0,(KEPT)
	bra	shown
1:	jmp	\panasonics
	.endm

up:	step	-1, 0, MOST, p_4004bf11
down:	step	1, MOST, 0, p_4004bf58
shown:	mov	1,d0				# the names show for three more seconds
	call	p_4004dc7e,[d2],8
	jmp	p_4004c001			# draws again

# The name, and before it the sign that the dial does something here, yellow as beside the looks (card.c). d0 x, d1 y, a0 text, a1 font.
name_drawn:
	mov	a0,d2
	cmp	NAME,d2
	bne	1f
	mov	d1,d2				# d2, d3 and a2 are free: the function ends here and restores them
	mov	SIGN,d0
	mov	4,d1
	call	p_4007ddd2,[d2,d3,a2,a3],36	# its width
	exthu	d0
	add	5,d0				# and a gap
	lsr	1,d0
	mov	d0,a2				# both together in the middle: half of it to each side
	mov	6,d0				# the colour
	mov	d0,(4,sp)
	mov	(0x24,sp),d0			# the layer
	mov	d0,(8,sp)
	mov	d3,d0
	sub	a2,d0
	mov	d2,d1
	mov	SIGN,a0
	mov	4,a1
	call	p_7bc4840b,[d2,d3,a2,a3],52
	mov	2,d0
	mov	d0,(4,sp)
	mov	(0x24,sp),d0
	mov	d0,(8,sp)
	mov	d3,d0
	add	a2,d0
	mov	d2,d1
	mov	NAME,a0
	mov	4,a1
1:	call	p_7bc4840b,[d2,d3,a2,a3],52
	jmp	p_40098941

# d0 is the power as metered, a guide number times 100. Leaves it in d2 and the most there is in d0, as Panasonic's two instructions.
# Half the light is the guide number by 1.414, a quarter is half of it. d1, a0 and mdr are free here.
power:	mov	d0,d2
	movhu	(0x740081ae),d0
	movbu	(0x74275e93),d1			# the flash setting
	cmp	FORCED,d1
	bne	9f
	movbu	(KEPT),d1
	add	-1,d1
	cmp	MOST-1,d1
	bhi	9f				# 0 too: no sign here
	mov	WEAKEST,d2
	cmp	MOST-1,d1
	beq	2f
	mov	d0,d2
	btst	1,d1
	beq	1f
	mov	d1,a0
	mov	181,d1				# of 256
	mul	d1,d2
	lsr	8,d2
	mov	a0,d1
1:	lsr	1,d1
	lsr	d1,d2
2:	clr	d1
	movhu	d1,(0x74275e82)			# no ISO on top to help the flash
9:	rets

# FUN_4007db98 gives a character of a text: d0 the text, d1 which one. Entered by CALL [d2],4.
text:	mov	d0,d2
	exthu	d2
	cmp	NAME,d2
	beq	1f
	cmp	SIGN,d2
	bne	other
	mov	3,d0				# the end
	extbu	d1
	cmp	0,d1
	bne	2f
	mov	0x1615,d0
2:	ret	[d2],4
1:	movbu	(KEPT),d2
	add	-1,d2
	cmp	MOST-1,d2
	bhi	other
	asl	4,d2
	extbu	d1
	add	d1,d2
	add	names,d2
	mov	d2,a0
	movbu	(a0),d0
	ret	[d2],4

names:						# 16 bytes each, 3 ends a text
	.irp	n, "FORCED FULL", "FORCED 1/2", "FORCED 1/4", "FORCED 1/8", "FORCED 1/16", "FORCED 1/32"
9:	.ascii	"\n"
	.fill	16-(.-9b), 1, 3
	.endr

# Must stay last: every other text. With other code of ours on this function, flashpower.py puts a jump to it here.
other:	mov	d0,d2				# what the hook took away
	exthu	d2
	cmp	7046,d2
	jmp	p_4007db9e
