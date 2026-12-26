# Panasonic's menu row MIN. SHTR SPEED on the GF1 (firmware 1.22), and the metering that follows it (docs/notes/gf1/20-min-shutter.md).
# The row, its text, icon and nine values (1, 3 to 10) are Panasonic's, switched off and without code. Panasonic's functions are named
# p_ADDRESS (link.ld): a bare number after CALL or JMP would be assembled as a distance. Each hook_* section goes over Panasonic's bytes.

	.equ	KEPT, 0x74003CA8	# free byte of the camera's settings: 3 to 10 is a speed, anything else OFF
	.equ	TEXTS, 0x2100		# our text numbers, past Panasonic's and the looks' (card.c)
	.equ	SHORT, 0x80		# added to a value: the speed as the row shows it

# --- from Panasonic's code to ours

	.section .hook_grey_on,"ax"		# FUN_40039445 sets ISO LIMIT SET's state by shooting mode, then that of item 0x7F, which
	.byte	0x10				# this menu does not have: now our item, 0x10
	.section .hook_grey_off,"ax"
	.byte	0x10
	.section .hook_open,"ax"		# item 0x10 in the jump table of FUN_4003e042, which opens a row's list
	.long	open
	.section .hook_store,"ax"		# in that of FUN_4003e8ab, which stores the value picked
	.long	store
	.section .hook_options,"ax"		# in the table of the menu's items: the names of its values
	.long	options
	.section .hook_show,"ax"		# in the jump table of FUN_40085a03, which gives the value a row shows
	.long	show
	.section .hook_state,"ax"		# in the REC menu's list: 1 not shown, 2 grey, 3 in use
	.byte	3
	.section .hook_text,"ax"		# FUN_4007db98
	jmp	text
	.section .hook_meter,"ax"		# 0x7BC58ED0 in FUN_7bc56c78: movhu d0,(0x742839da), where d0 is 0
	calls	meter

	.text
open:	movbu	(KEPT),d3			# d3: the value the list opens at
	cmp	3,d3
	bcs	1f
	cmp	10,d3
	bls	2f
1:	mov	1,d3
2:	jmp	p_4003e1e7

store:	movhu	(0x7412f88c),d0
	movbu	d0,(KEPT)
	jmp	p_4003eeae			# sends the settings and draws again, as for every row

show:	movbu	(KEPT),d2			# d2: the value. No `calls` here: the function ends with `retf`, which returns by mdr
	cmp	3,d2
	bcs	1f
	cmp	10,d2
	bhi	1f
	add	SHORT,d2
	extbu	d2
	jmp	p_40085e31
1:	mov	1,d2
	jmp	p_40085e31

# The least shutter speed of ISO AUTO is 1/30 plus the largest of three shifts, in 1/256 stop. This writes the third, which stock
# leaves at 0: the speed picked, in P and A with ISO AUTO or INTELLIGENT ISO, without flash, not in a movie. d0 and d1 are free here.
meter:	movbu	(0x74276bc8),d0			# shooting mode
	cmp	0x0b,d0
	beq	1f
	cmp	0x10,d0
	bne	9f
1:	movbu	(0x74276e8a),d0			# manual exposure in movies
	cmp	0,d0
	bne	9f
	movbu	(0x74275ad0),d0			# a movie runs
	cmp	5,d0
	beq	9f
	movbu	(0x74276c24),d0			# 0 ISO AUTO, 1 INTELLIGENT ISO, else a set ISO
	cmp	1,d0
	bhi	9f
	movhu	(0x74275e88),d0			# the flash fires
	btst	8,d0
	bne	9f
	movbu	(KEPT),d0
	add	-3,d0
	cmp	7,d0
	bhi	9f				# below 3 too: no sign here
	add	d0,d0
	add	shifts,d0
	mov	a0,d1
	mov	d0,a0
	movhu	(a0),d0
	mov	d1,a0
	bra	8f
9:	clr	d0
8:	movhu	d0,(0x742839da)
	rets

# FUN_4007db98 gives a character of a text: d0 the text, d1 which one. Entered by CALL [d2],4.
text:	mov	d0,d2
	exthu	d2
	add	-TEXTS,d2
	cmp	16,d2
	bcc	other
	asl	3,d2
	extbu	d1
	add	d1,d2
	add	names,d2
	mov	d2,a0
	movbu	(a0),d0
	ret	[d2],4

	.balign	4
options:					# value, text, kind (2 a picture, 4 text), colours; as ISO LIMIT SET's at 0x403748DC
	.macro	option value, text, kind
	.short	\value, \text, \kind, 0
	.long	0x40373604, 0
	.endm
	option	1, 0x353, 2			# Panasonic's OFF
	.irp	n, 0, 1, 2, 3, 4, 5, 6, 7
	option	3+\n, TEXTS+\n, 4
	option	SHORT+3+\n, TEXTS+8+\n, 4
	.endr
	.short	0xffff, 0, 0, 0
	.long	0, 0
shifts:	.short	0x100, 0x155, 0x1ab, 0x200, 0x255, 0x2ab, 0x300, 0x400
names:						# 8 bytes each, 3 ends a text. In the row without 1/, or it runs into the row's name
	.irp	n, "1/60", "1/80", "1/100", "1/125", "1/160", "1/200", "1/250", "1/500", "60", "80", "100", "125", "160", "200", "250", "500"
9:	.ascii	"\n"
	.fill	8-(.-9b), 1, 3
	.endr

# Must stay last: every other text. With the looks in the image, minshutter.py puts a jump to their code here.
other:	mov	d0,d2				# what the hook took away
	exthu	d2
	cmp	7046,d2
	jmp	p_4007db9e
