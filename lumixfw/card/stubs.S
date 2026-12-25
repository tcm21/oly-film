# Between Panasonic's code and card.c (GF1, firmware 1.22). Panasonic's compiler passes pointers in a0 and a1, numbers in d0 and d1,
# the rest from (4,sp), and its functions are entered by CALL, which saves the registers named with it. GCC's functions take d0, d1 and then
# (12,sp), save d2, d3, a2 and a3 themselves, and need a free word at (sp) for the return address, as Panasonic's do.
# Panasonic's functions are named p_ADDRESS (link.ld): a bare number after CALL or JMP would be assembled as a distance.
# Each hook_* section is what goes over Panasonic's code: lumixfw/card.py names the places.

# --- from Panasonic's code to ours

	.section .hook_load,"ax"		# 0x4000199C, startup task: call 0x4000224c,[d2,d3],16 (battery test)
	jmp	load
	.section .hook_tables,"ax"		# 0x7BC8623A in FUN_7bc860f4: call 0x7bc86360,[d2,d3,a2,a3],20
	jmp	tables
	.section .hook_gains,"ax"		# 0x7BC7A03D in FUN_7bc79f4e: movhu (16,sp),d0; mov (8,sp),a0
	jmp	gains
	.section .hook_levels,"ax"		# 0x7BCA892E in FUN_7bca8912: four movhu of one level
	jmp	levels
	.section .hook_exposure,"ax"		# 0x7BC56DD7 in FUN_7bc56c78: movbu (0x74276e4e),d0
	calls	exposure
	.section .hook_warmth,"ax"		# 0x7BC7C954 in FUN_7bc7c50f: movbu (30,a1),d0; cmp 4,d0
	jmp	warmth
	.section .hook_text,"ax"		# 0x4007DB98, FUN_4007db98
	jmp	text

	.section .hook_dial_back,"ax"		# 0x4036B338 and 0x4036B340, the keys of FUN_4004afdc (FILM MODE button's screen): codes 15, 16
	.long	dial_back
	.section .hook_dial_on,"ax"
	.long	dial_on

	.section .hook_screen,"ax"		# 0x40062CEC, the last call of FUN_40062a94: call 0x7bc4840b,[d2,d3,a2,a3],52
	jmp	screen

	.section .text.stubs,"ax"
screen:	call	p_7bc4840b,[d2,d3,a2,a3],52
	calls	_card_screen
	jmp	p_40062cf3

dial_back:					# as left if it is not ours
	mov	1,d0
	calls	_card_dial
	cmp	0,d0
	bne	1f
	jmp	p_4004b152
dial_on:					# as right
	clr	d0
	calls	_card_dial
	cmp	0,d0
	bne	1f
	jmp	p_4004b159
1:	jmp	p_4004b15e			# a handled key: draw the screen again

load:	call	p_4000224c,[d2,d3],16
	calls	_card_load
	jmp	p_400019a1

tables:	call	p_7bc86360,[d2,d3,a2,a3],20	# a0 and a3: settings, a1 and a2: block
	mov	a3,d0
	mov	a2,d1
	calls	_card_tables
	jmp	p_7bc8623f

gains:	mov	sp,a0
	add	16,a0
	mov	a0,d0
	add	2,a0
	mov	a0,d1
	calls	_card_gains
	movhu	(16,sp),d0
	mov	(8,sp),a0
	jmp	p_7bc7a042

levels:	movhu	d0,(4,sp)
	movhu	d0,(6,sp)
	movhu	d0,(8,sp)
	movhu	d0,(10,sp)
	mov	sp,a0
	add	4,a0
	mov	a0,d0
	calls	_card_levels
	jmp	p_7bca893a

exposure:					# gives d0, leaves the rest as it was
	add	-20,sp
	mov	d1,(4,sp)
	mov	a0,(8,sp)
	mov	a1,(12,sp)
	movbu	(0x74276e4e),d0
	movbu	(0x74276bc8),d1
	calls	_card_film
	mov	(4,sp),d1
	mov	(8,sp),a0
	mov	(12,sp),a1
	add	20,sp
	rets

warmth:	add	-20,sp
	mov	d1,(4,sp)
	mov	a0,(8,sp)
	mov	a1,(12,sp)
	mov	(0x742874a0),a0
	movbu	(30,a1),d0
	movbu	(a0),d1
	calls	_card_film
	mov	(4,sp),d1
	mov	(8,sp),a0
	mov	(12,sp),a1
	add	20,sp
	cmp	4,d0
	bne	1f
	jmp	p_7bc7c95b
1:	jmp	p_7bc7c978

text:	add	-8,sp				# entered by CALL [d2],4, so (sp) is not free
	mov	a1,(4,sp)
	calls	_card_text
	mov	(4,sp),a1
	add	8,sp
	ret	[d2],4

# --- from ours to Panasonic's

	.macro	fw name, address, regs:vararg
	.global	_\name
_\name:	add	-8,sp
	call	\address,\regs
	add	8,sp
	rets
	.endm

	.global	_fw_open, _fw_read, _fw_close, _fw_card_start, _fw_mount
_fw_open:
	mov	d0,a0
	mov	d1,a1
	add	-8,sp
	call	p_7bc46f9e,[d2,d3,a2],24
	add	8,sp
	mov	a0,d0
	rets
_fw_read:
	mov	d0,a0
	mov	d1,a1
	mov	(12,sp),d0
	add	-8,sp
	call	p_7bc4704f,[a2],20
	add	8,sp
	rets
_fw_close:
	mov	d0,a0
	add	-8,sp
	call	p_7bc47033,[d2],8
	add	8,sp
	rets
_fw_card_start:
	clr	d0
	mov	d0,a0
	mov	d0,a1
	add	-8,sp
	call	p_400f1010,[d2,d3,a2,a3],36
	add	8,sp
	rets
_fw_mount:
	mov	d0,a0
	clr	d0
	add	-8,sp
	call	p_400f19a1,[d2,d3,a2,a3],36
	add	8,sp
	rets
	.global	_fw_draw, _fw_panel, _fw_width
_fw_draw:					# text, font, x, y, colour, layer
	mov	d0,a0
	mov	d1,a1
	add	-16,sp
	mov	(36,sp),d0
	mov	d0,(4,sp)
	mov	(40,sp),d0
	mov	d0,(8,sp)
	mov	(28,sp),d0
	mov	(32,sp),d1
	call	p_7bc4840b,[d2,d3,a2,a3],52
	add	16,sp
	rets
_fw_panel:					# width, height, x, y, round, colour, layer
	mov	d0,a0
	mov	d1,a1
	add	-16,sp
	mov	(36,sp),d0
	mov	d0,(4,sp)
	mov	(40,sp),d0
	mov	d0,(8,sp)
	mov	(44,sp),d0
	mov	d0,(12,sp)
	mov	(28,sp),d0
	mov	(32,sp),d1
	call	p_4008dada,[d2,d3,a2,a3],56
	add	16,sp
	rets
_fw_width:					# text, font
	add	-8,sp
	call	p_4007ddd2,[d2,d3,a2,a3],36
	add	8,sp
	exthu	d0
	rets
	.global	_fw_send_settings
_fw_send_settings:
	add	-8,sp
	call	p_4001d5e9,[],0
	add	8,sp
	rets
	fw	fw_card_in, p_40101c37, [d2,d3],8
	fw	fw_unmount, p_40102660, [d2,d3,a2,a3],24
	fw	fw_take, p_7bd0587d, [d2,d3,a2,a3],20
	fw	fw_give, p_7bd03f9e, [d2,d3,a2],16
	fw	fw_hold, p_7bd04650, [d2,a2],12
	fw	fw_go_on, p_7bd03cb0, [d2,d3,a2],16
