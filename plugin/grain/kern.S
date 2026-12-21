/*
 * void grain_row(uint32_t *row, const uint8_t *noise, const int16_t *table, const uint32_t *end)
 * (grain.h). Base MN103 instructions only: no AM33.
 *
 * A group of 4 words is one 128-bit number with sample i at bits 12i..12i+11. Each sample's change
 * keeps it inside 0..4095, so adding change << 12i to that number is all it takes: nothing is masked
 * back in, and only samples 2 and 5, which straddle two words, need the add carried into the next
 * word. The change is table[level][sample >> 6], at byte offset ((sample >> 5) & 0x7e) of the
 * level's row of 128 bytes.
 *
 * a0 the group, a1 the noise, a2 the quad's table row, a3 the table; d0 / d3 the two words in hand,
 * d1 / d2 scratch.
 */

	/* the next quad's noise level -> its table row in a2 (uses d2) */
	.macro	LEVEL
	movbu	(a1),d2
	inc	a1
	asl	7,d2
	mov	a3,a2
	add	d2,a2
	.endm

	/* the change of the sample whose (sample >> 5) sits at bits \at of \word, into d1 */
	.macro	CHANGE word, at
	mov	\word,d1
	.if	\at
	lsr	\at,d1
	.endif
	and	0x7e,d1
	movhu	(d1,a2),d1
	.endm

	/* a sample inside one word, at bit \sh: exth only where the shift keeps the upper half */
	.macro	SAMPLE word, sh
	CHANGE	\word, \sh+5
	.if	\sh < 16
	exth	d1
	.endif
	.if	\sh
	asl	\sh,d1
	.endif
	add	d1,\word
	.endm

	.section .text.grain_row,"ax"
	.global	_grain_row
	.type	_grain_row,@function
_grain_row:
	movm	[d2,d3,a2,a3],(sp)
	mov	d0,a0
	mov	d1,a1
	mov	(28,sp),a3			/* table */

.Lgroup:
	mov	(a0),d0				/* w0 */
	mov	(4,a0),d3			/* w1 */

	LEVEL
	SAMPLE	d0, 0				/* s0 */
	SAMPLE	d0, 12				/* s1 */

	LEVEL
	/* s2: w0 bits 24..31, w1 bits 0..3 */
	mov	d0,d1
	lsr	29,d1
	mov	d3,d2
	asl	3,d2
	or	d2,d1
	and	0x7e,d1
	movhu	(d1,a2),d1
	exth	d1
	mov	d1,d2
	asr	8,d2				/* the change << 24, high word */
	asl	24,d1				/* and low word */
	add	d1,d0
	addc	d2,d3
	mov	d0,(a0)
	SAMPLE	d3, 4				/* s3 */

	LEVEL
	SAMPLE	d3, 16				/* s4 */
	/* s5: w1 bits 28..31, w2 bits 0..7 */
	mov	(8,a0),d0			/* w2 */
	CHANGE	d0, 1
	exth	d1
	mov	d1,d2
	asr	4,d2
	asl	28,d1
	add	d1,d3
	addc	d2,d0
	mov	d3,(4,a0)

	LEVEL
	SAMPLE	d0, 8				/* s6 */
	SAMPLE	d0, 20				/* s7 */
	mov	d0,(8,a0)

	LEVEL
	mov	(12,a0),d3			/* w3 */
	SAMPLE	d3, 0				/* s8 */
	SAMPLE	d3, 12				/* s9 */
	mov	d3,(12,a0)

	add	16,a0
	mov	(32,sp),d1			/* end */
	cmp	d1,a0
	bne	.Lgroup

	ret	[d2,d3,a2,a3],16
	.size	_grain_row,.-_grain_row
