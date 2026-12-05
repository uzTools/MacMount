/*
 * mm_moof_gcr.S — a GCR data field's 175 groups, for a 68000.
 *
 * OPEN_ITEMS.md section 2.47: the hot loop of a mounted MOOF.  The C in
 * src/mm_moof.c (gcr_groups) is the reference and what every other
 * machine runs; this is the same function, hashed against it on every
 * track of every MOOF in fixtures/real.
 *
 *   long mm_moof_gcr_groups(BitIn *b, uint8_t *out, uint8_t *tag,
 *                           const uint8_t *gcr6, uint32_t (*slow)(BitIn *));
 *
 * Returns c1 | c2 << 8 | c3 << 16, or -1 at the first disk byte the code
 * never writes; b's bit register, read pointer and window are written
 * back either way.  The table and the slow path come in as arguments, so
 * nothing here names a symbol: a code resource is never relocated.
 *
 * WHAT MAKES IT FASTER THAN THE C:
 *   - the bit register, the read pointer, the window's count and all
 *     three sums stay in registers for the whole field;
 *   - a disk byte is one rotate: rol.l #8 brings the top byte down to be
 *     looked up and clr.b drops it, where the C shifts twice;
 *   - the sums are bytes added with addx.b, so the carry the Sony
 *     driver's checksum threads through them IS the processor's X bit,
 *     where the C compares each with 0xFF and masks it.
 *
 * Registers, for the whole field:
 *   d0  index into the table; bits 8-31 are kept zero
 *   d1  the disk byte's six bits, then the byte made from them
 *   d2  the bit register, next bit in bit 31 (BitIn.acc)
 *   d3  the group's first two bytes, until stored
 *   d4  c1    d5  c2    d6  c3
 *   d7  a carry kept across a disk byte, and the high bits' scratch
 *   a0  b     a1  where the bytes go, or 0     a2  the table
 *   a3  BitIn.p     a4  BitIn.fast     a6  BitIn.n
 * a5 is never touched.
 */

#define B_ACC   24
#define B_N     28
#define B_P     40
#define B_FAST  48

/* The frame: four bytes of locals, ten registers, the return address. */
#define L_LEFT  0               /* word: groups left in this run        */
#define L_W0    2               /* byte: the group's first disk byte    */
#define L_RUN   3               /* byte: 0 the tag's groups, else out's */
#define A_B     48
#define A_OUT   52
#define A_TAG   56
#define A_GCR6  60
#define A_SLOW  64

/*
 * The next disk byte's six bits into d1, N set for one the code never
 * writes.  Fewer than eight bits in hand is the next three bytes of the
 * file appended, out of the window; a byte whose top bit is not where it
 * should be, or a window too short to refill from, is the C's slow path.
 */
	.macro	SIX
	cmpa.w	#8,%a6
	bge.s	1f
	cmpa.w	#3,%a4
	blt.s	3f
	move.b	(%a3)+,%d1
	lsl.w	#8,%d1
	move.b	(%a3)+,%d1
	swap	%d1
	move.b	(%a3)+,%d1
	lsl.w	#8,%d1			/* b0 << 24 | b1 << 16 | b2 << 8 */
	move.w	%a6,%d0			/* n < 8, so d0 stays an index  */
	lsr.l	%d0,%d1
	or.l	%d1,%d2
	adda.w	#24,%a6
	subq.l	#3,%a4
1:	tst.l	%d2
	bpl.s	3f
	rol.l	#8,%d2
	move.b	%d2,%d0
	clr.b	%d2
	subq.w	#8,%a6
	move.b	(0,%a2,%d0.w),%d1
	bra.s	4f
3:	bsr.w	.Lslow
	tst.b	%d1
4:	bmi.w	.Lbad
	.endm

/*
 * One group: four disk bytes, three bytes out (two in the last), the
 * sums carried on — gcr_groups' GCR_GROUP step for step.  The bytes are
 * stored only once the group's last disk byte has read.
 */
	.macro	GROUP last
	SIX
	move.b	%d1,L_W0(%sp)
	SIX
	move.b	L_W0(%sp),%d7
	lsl.b	#2,%d7
	andi.b	#0xC0,%d7
	or.b	%d7,%d1
	rol.b	#1,%d4			/* c1, its top bit round to bit 0 */
	eor.b	%d4,%d1			/* the first byte                */
	move.b	%d1,%d3
	move.b	%d4,%d7
	lsr.b	#1,%d7			/* X: what c1 rotated out        */
	addx.b	%d1,%d6			/* c3 += byte + X                */
	scs	%d7			/* and its carry, kept           */
	SIX
	move.b	L_W0(%sp),%d0
	lsl.b	#4,%d0
	andi.b	#0xC0,%d0
	or.b	%d0,%d1
	eor.b	%d6,%d1			/* the second byte               */
	neg.b	%d7			/* X: c3's carry                 */
	addx.b	%d1,%d5			/* c2 += byte + X                */
	scs	%d7			/* its carry, kept: next to the
					   addx, as swap and move clear C */
	swap	%d3
	move.b	%d1,%d3
	.if	\last == 0
	SIX
	move.b	L_W0(%sp),%d0
	lsl.b	#6,%d0
	andi.b	#0xC0,%d0
	or.b	%d0,%d1
	eor.b	%d5,%d1			/* the third byte                */
	neg.b	%d7			/* X: c2's carry                 */
	addx.b	%d1,%d4			/* c1 += byte + X                */
	.endif
	cmpa.w	#0,%a1
	beq.s	5f
	swap	%d3
	move.b	%d3,(%a1)+
	swap	%d3
	move.b	%d3,(%a1)+
	.if	\last == 0
	move.b	%d1,(%a1)+
	.endif
5:
	.endm

	.section .text.mm_moof_gcr_groups,"ax",@progbits
	.globl	mm_moof_gcr_groups
	.even
mm_moof_gcr_groups:
	movem.l	%d2-%d7/%a2-%a4/%a6,-(%sp)
	subq.l	#4,%sp
	movea.l	A_B(%sp),%a0
	movea.l	A_GCR6(%sp),%a2
	move.l	B_ACC(%a0),%d2
	movea.l	B_N(%a0),%a6
	movea.l	B_P(%a0),%a3
	movea.l	B_FAST(%a0),%a4
	moveq	#0,%d0
	moveq	#0,%d4
	moveq	#0,%d5
	moveq	#0,%d6
	/* Groups 0-3 to the tag, 4-173 to out, and 174, the last, to out. */
	movea.l	A_TAG(%sp),%a1
	move.w	#4,L_LEFT(%sp)
	clr.b	L_RUN(%sp)
.Lgroup:
	GROUP	0
	subq.w	#1,L_LEFT(%sp)
	bne.w	.Lgroup
	tst.b	L_RUN(%sp)
	bne.s	.Llast
	st	L_RUN(%sp)
	movea.l	A_OUT(%sp),%a1
	move.w	#170,L_LEFT(%sp)
	bra.w	.Lgroup
.Llast:
	GROUP	1
	moveq	#0,%d0
	move.b	%d6,%d0
	swap	%d0
	moveq	#0,%d1
	move.b	%d5,%d1
	lsl.w	#8,%d1
	or.l	%d1,%d0
	move.b	%d4,%d0
	bra.s	.Lout
.Lbad:
	moveq	#-1,%d0
.Lout:
	move.l	%d2,B_ACC(%a0)
	move.l	%a6,B_N(%a0)
	move.l	%a3,B_P(%a0)
	move.l	%a4,B_FAST(%a0)
	addq.l	#4,%sp
	movem.l	(%sp)+,%d2-%d7/%a2-%a4/%a6
	rts

/*
 * The slow path: the register handed back to b, the C's six_slow called
 * on it, and everything it may have moved taken back.  Six bits or 0xFF
 * in d1.  Reached by bsr from the field, so the arguments are four bytes
 * further up, and eight more once a0 and a1 are kept, and four more once
 * b is pushed.
 */
.Lslow:
	move.l	%d2,B_ACC(%a0)
	move.l	%a6,B_N(%a0)
	move.l	%a3,B_P(%a0)
	move.l	%a4,B_FAST(%a0)
	movem.l	%a0-%a1,-(%sp)
	move.l	%a0,-(%sp)
	movea.l	A_SLOW+16(%sp),%a1
	jsr	(%a1)
	addq.l	#4,%sp
	movem.l	(%sp)+,%a0-%a1
	move.l	%d0,%d1
	moveq	#0,%d0
	move.l	B_ACC(%a0),%d2
	movea.l	B_N(%a0),%a6
	movea.l	B_P(%a0),%a3
	movea.l	B_FAST(%a0),%a4
	rts
