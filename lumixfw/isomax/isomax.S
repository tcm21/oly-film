# ISO LIMIT SET at OFF means ISO 3200 on the GF1 (firmware 1.22), not Panasonic's 400 (docs/notes/gf1/20-min-shutter.md).
# FUN_7bc56c78 reads the limit in three places, each a movbu (0x74276e41),d0 of 6 bytes; a calls of the same length takes its place.
# The setting itself stays OFF, for the menu and for everything else.

	.section .hook_1,"ax"
	calls	limit
	.section .hook_2,"ax"
	calls	limit
	.section .hook_3,"ax"
	calls	limit

# d0: the limit as an ISO number (21 OFF, 20 is 3200). d1 is free in all three places.
	.text
limit:	movbu	(0x74276e41),d0
	cmp	21,d0
	bne	9f
	movbu	(0x74276bc8),d1			# shooting mode: P, A or S, where the menu offers the limit
	cmp	0x0b,d1
	beq	1f
	cmp	0x10,d1
	beq	1f
	cmp	0x11,d1
	bne	9f
1:	movbu	(0x74276e8a),d1			# manual exposure in movies
	cmp	0,d1
	bne	9f
	movbu	(0x74275ad0),d1			# a movie runs
	cmp	5,d1
	beq	9f
	movhu	(0x74275e88),d1			# the flash fires
	btst	8,d1
	bne	9f
	mov	20,d0
9:	rets
