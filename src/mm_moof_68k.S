/*
 * mm_moof_68k.S — a MOOF's hot loops, for a 68000: a GCR data field's
 * 175 groups, an MFM data field's 514 bytes, and MFM's search for a sync.
 *
 * Decision 12 as amended.  The C in src/mm_moof.c (gcr_groups,
 * mfm_field, mfm_scan) is the reference and what every other machine
 * runs; these are the same functions, hashed against it on every track
 * of every MOOF in fixtures/real (make moofsame, in ci.sh).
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

/* ------------------------------------------------------------------ */
/* MFM: a data field's 514 bytes                                       */
/* ------------------------------------------------------------------ */

/*
 *   long mm_moof_mfm_field(BitIn *b, uint8_t *to, uint8_t *tail,
 *                          uint32_t crc, const uint16_t *crcTable,
 *                          void (*fill)(BitIn *));
 *
 * mfm_field in src/mm_moof.c, the reference: 512 bytes to `to` unless it
 * is null, two to tail, the CRC carried over all of them returned, or -1
 * at the budget's end.  A byte is sixteen cells off the top of the bit
 * register — swap and clr.w — its data bits gathered by three halvings
 * of the gaps between them, a step of the CRC out of `crcTable`, and a
 * store.  Fewer than sixteen cells in hand is two
 * more bytes of the file appended, or the C's bits_fill when the window
 * is short.
 *
 *   d0 d1 scratch   d2 acc   d3 n   d4 crc   d5 count
 *   a0 b   a1 to, then tail   a3 p   a4 fast   a6 crcTable
 */
#define F_B     40
#define F_TO    44
#define F_TAIL  48
#define F_CRC   52
#define F_TABLE 56
#define F_FILL  60

	.macro	MFMBYTE
	cmpi.w	#16,%d3
	bge.s	2f
	cmpa.w	#2,%a4
	blt.s	3f
	moveq	#0,%d0
	move.b	(%a3)+,%d0
	lsl.w	#8,%d0
	move.b	(%a3)+,%d0
	moveq	#16,%d1
	sub.w	%d3,%d1
	lsl.l	%d1,%d0
	or.l	%d0,%d2
	addi.w	#16,%d3
	subq.l	#2,%a4
	bra.s	2f
3:	bsr.w	.Lmfm_fill
	cmpi.w	#16,%d3
	blt.w	.Lmfm_end
2:	swap	%d2
	move.w	%d2,%d0			/* the sixteen cells              */
	clr.w	%d2
	subi.w	#16,%d3
	andi.w	#0x5555,%d0		/* the data cells                 */
	move.w	%d0,%d1
	lsr.w	#1,%d1
	or.w	%d1,%d0
	andi.w	#0x3333,%d0
	move.w	%d0,%d1
	lsr.w	#2,%d1
	or.w	%d1,%d0
	andi.w	#0x0F0F,%d0
	move.w	%d0,%d1
	lsr.w	#4,%d1
	or.b	%d0,%d1			/* the byte                       */
	rol.w	#8,%d4			/* crc >> 8 in the low byte       */
	moveq	#0,%d0
	move.b	%d4,%d0
	eor.b	%d1,%d0
	add.w	%d0,%d0
	clr.b	%d4			/* crc << 8                       */
	move.w	(0,%a6,%d0.w),%d0
	eor.w	%d0,%d4
	.endm

	.section .text.mm_moof_mfm_field,"ax",@progbits
	.globl	mm_moof_mfm_field
	.even
mm_moof_mfm_field:
	movem.l	%d2-%d6/%a2-%a4/%a6,-(%sp)
	movea.l	F_B(%sp),%a0
	movea.l	F_TO(%sp),%a1
	movea.l	F_TABLE(%sp),%a6
	move.l	F_CRC(%sp),%d4
	move.l	B_ACC(%a0),%d2
	move.l	B_N(%a0),%d3
	movea.l	B_P(%a0),%a3
	movea.l	B_FAST(%a0),%a4
	move.w	#511,%d5
.Lmfm_loop:
	MFMBYTE
	cmpa.w	#0,%a1
	beq.s	1f
	move.b	%d1,(%a1)+
1:	dbf	%d5,.Lmfm_loop
	movea.l	F_TAIL(%sp),%a1
	MFMBYTE
	move.b	%d1,(%a1)+
	MFMBYTE
	move.b	%d1,(%a1)
	moveq	#0,%d0
	move.w	%d4,%d0
	bra.s	.Lmfm_out
.Lmfm_end:
	moveq	#-1,%d0
.Lmfm_out:
	move.l	%d2,B_ACC(%a0)
	move.l	%d3,B_N(%a0)
	move.l	%a3,B_P(%a0)
	move.l	%a4,B_FAST(%a0)
	movem.l	(%sp)+,%d2-%d6/%a2-%a4/%a6
	rts

/* bits_fill, through the pointer it came in as: four bytes up for the
   bsr, eight for a0 and a1, four for b pushed. */
.Lmfm_fill:
	move.l	%d2,B_ACC(%a0)
	move.l	%d3,B_N(%a0)
	move.l	%a3,B_P(%a0)
	move.l	%a4,B_FAST(%a0)
	movem.l	%a0-%a1,-(%sp)
	move.l	%a0,-(%sp)
	movea.l	F_FILL+16(%sp),%a1
	jsr	(%a1)
	addq.l	#4,%sp
	movem.l	(%sp)+,%a0-%a1
	move.l	B_ACC(%a0),%d2
	move.l	B_N(%a0),%d3
	movea.l	B_P(%a0),%a3
	movea.l	B_FAST(%a0),%a4
	rts

/* ------------------------------------------------------------------ */
/* MFM: the search for a sync, a cell at a time                        */
/* ------------------------------------------------------------------ */

/*
 *   uint32_t mm_moof_mfm_scan(BitIn *b, uint32_t reg);
 *
 * mfm_scan in src/mm_moof.c, the reference: the cells in hand shifted one
 * by one into the sixteen-bit window `reg` until it reads $4489 or none
 * is left; the window returned, b's register and count written back.
 * add.l puts the top cell in X and addx.w shifts it into the window:
 * four instructions a cell, the loop's dbeq included.
 */
	.section .text.mm_moof_mfm_scan,"ax",@progbits
	.globl	mm_moof_mfm_scan
	.even
mm_moof_mfm_scan:
	move.l	%d2,-(%sp)
	movea.l	8(%sp),%a0
	move.l	12(%sp),%d0
	move.l	B_ACC(%a0),%d1
	move.l	B_N(%a0),%d2
	subq.w	#1,%d2
	bmi.s	2f
1:	add.l	%d1,%d1
	addx.w	%d0,%d0
	cmpi.w	#0x4489,%d0
	dbeq	%d2,1b
	beq.s	3f			/* found: d2 cells are left       */
2:	moveq	#0,%d2			/* ran out                        */
3:	move.l	%d1,B_ACC(%a0)
	move.l	%d2,B_N(%a0)
	andi.l	#0xFFFF,%d0
	move.l	(%sp)+,%d2
	rts

/* ------------------------------------------------------------------ */
/* GCR: the search for an address mark                                 */
/* ------------------------------------------------------------------ */

/*
 *   long mm_moof_gcr_seek(BitIn *b, uint32_t *since, uint32_t *k,
 *                         int (*nibble)(BitIn *));
 *
 * gcr_seek in src/mm_moof.c, the reference: disk bytes until $D5 $AA $96
 * (1), `since` past 1500 (0), or the budget's end (-1).  A disk byte is
 * the rotate of the data field once its top bit is in place, and a zero
 * in front of it — two after every self-sync byte of a gap — is shifted
 * out here; only a window too short to refill from is the C's
 * gcr_nibble.
 *
 *   d0 the disk byte   d1 scratch   d2 acc   d3 n   d4 since   d5 k
 *   d6 the mark byte wanted next   a0 b   a3 p   a4 fast
 */
#define S_B      36
#define S_SINCE  40
#define S_K      44
#define S_NIBBLE 48

	.section .text.mm_moof_gcr_seek,"ax",@progbits
	.globl	mm_moof_gcr_seek
	.even
mm_moof_gcr_seek:
	movem.l	%d2-%d6/%a2-%a4,-(%sp)
	movea.l	S_B(%sp),%a0
	move.l	B_ACC(%a0),%d2
	move.l	B_N(%a0),%d3
	movea.l	B_P(%a0),%a3
	movea.l	B_FAST(%a0),%a4
	movea.l	S_SINCE(%sp),%a1
	move.l	(%a1),%d4
	movea.l	S_K(%sp),%a1
	move.l	(%a1),%d5
	move.b	#0xD5,%d6
	cmpi.w	#1,%d5
	bne.s	1f
	move.b	#0xAA,%d6
1:	cmpi.w	#2,%d5
	bne.s	.Lseek_next
	move.b	#0x96,%d6
.Lseek_next:
	cmpi.w	#8,%d3
	bge.s	2f
	cmpa.w	#3,%a4
	blt.s	.Lseek_slow
	moveq	#0,%d0
	move.b	(%a3)+,%d1
	lsl.w	#8,%d1
	move.b	(%a3)+,%d1
	swap	%d1
	move.b	(%a3)+,%d1
	lsl.w	#8,%d1
	move.w	%d3,%d0
	lsr.l	%d0,%d1
	or.l	%d1,%d2
	addi.w	#24,%d3
	subq.l	#3,%a4
2:	tst.l	%d2
	bmi.s	3f
	add.l	%d2,%d2			/* a zero between disk bytes: skip */
	subq.w	#1,%d3
	bra.s	.Lseek_next
3:	rol.l	#8,%d2
	moveq	#0,%d0
	move.b	%d2,%d0
	clr.b	%d2
	subq.w	#8,%d3
.Lseek_have:
	addq.l	#1,%d4
	cmpi.l	#1500,%d4
	bhi.s	.Lseek_limit
	cmp.b	%d6,%d0
	bne.s	.Lseek_miss
	addq.l	#1,%d5
	cmpi.w	#3,%d5
	beq.s	.Lseek_found
	move.b	#0xAA,%d6
	cmpi.w	#1,%d5
	beq.s	.Lseek_next
	move.b	#0x96,%d6
	bra.s	.Lseek_next
.Lseek_miss:
	moveq	#0,%d5
	move.b	#0xD5,%d6
	bra.s	.Lseek_next

/* gcr_nibble through its pointer: b's register handed back first, and
   taken again after. */
.Lseek_slow:
	move.l	%d2,B_ACC(%a0)
	move.l	%d3,B_N(%a0)
	move.l	%a3,B_P(%a0)
	move.l	%a4,B_FAST(%a0)
	move.l	%a0,-(%sp)
	movea.l	S_NIBBLE+4(%sp),%a1
	jsr	(%a1)
	movea.l	(%sp)+,%a0
	move.l	B_ACC(%a0),%d2
	move.l	B_N(%a0),%d3
	movea.l	B_P(%a0),%a3
	movea.l	B_FAST(%a0),%a4
	tst.l	%d0
	bpl.s	.Lseek_have
	moveq	#-1,%d0
	bra.s	.Lseek_out
.Lseek_limit:
	moveq	#0,%d0
	bra.s	.Lseek_out
.Lseek_found:
	moveq	#1,%d0
.Lseek_out:
	move.l	%d2,B_ACC(%a0)
	move.l	%d3,B_N(%a0)
	move.l	%a3,B_P(%a0)
	move.l	%a4,B_FAST(%a0)
	movea.l	S_SINCE(%sp),%a1
	move.l	%d4,(%a1)
	movea.l	S_K(%sp),%a1
	move.l	%d5,(%a1)
	movem.l	(%sp)+,%d2-%d6/%a2-%a4
	rts
