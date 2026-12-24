/* hwq.c - MAC hardware message queues (MAC + 0x930 + 8 q: write/read index,
 * 5-bit ring of 16-bit slots at MAC(0) | 0x1800 | q << 5), open-source.
 *   hwq_full(q)                stock 0xF9FA  1 if a push would overflow
 *   hwq_peek(q)                stock 0xFA2C  last pushed word, 0 if empty
 *   hwq_push(v, q)             stock 0xFA6E  1 if pushed, 0 if full
 *   sq_peek(q)                 stock 0xF9BC  same for the SQRAM queues whose
 *                                            index pointers sit at 0xC00031A0
 * All under irq_save / irq_restore.
 */
#include "os.h"

u32 hwq_full(u32 q)
{
	u32 a, b;

	q &= 7;
	irq_save();
	a = REG32(MAC_REGS + 0x930 + 8 * q);
	b = REG32(MAC_REGS + 0x934 + 8 * q);
	irq_restore();
	return ((a + 2) << 27) == (b << 27);
}

u32 hwq_peek(u32 q)
{
	u32 a, b, v = 0;

	q &= 7;
	irq_save();
	a = REG32(MAC_REGS + 0x930 + 8 * q);
	b = REG32(MAC_REGS + 0x934 + 8 * q);
	if ((b << 27) != (a << 27))
		v = REG32(REG32(MAC_REGS) | (((a - 2) & 0x1F) << 1) | 0x1800 | (q << 5));
	irq_restore();
	return v;
}

u32 hwq_push(u32 v, u32 q)
{
	u32 a, b;

	q &= 7;
	irq_save();
	a = REG32(MAC_REGS + 0x930 + 8 * q);
	b = REG32(MAC_REGS + 0x934 + 8 * q);
	if (((a + 2) << 27) == (b << 27)) {
		irq_restore();
		return 0;
	}
	REG32(REG32(MAC_REGS) | ((a & 0x1F) << 1) | 0x1800 | (q << 5)) = v;
	REG32(MAC_REGS + 0x930 + 8 * q) = (a + 2) & 0x3F;
	irq_restore();
	return 1;
}

u32 sq_peek(u32 q)
{
	u32 w, r, v = 0;

	irq_save();
	w = REG32(REG32(TXQ_WRITE + 4 * q));
	r = REG32(REG32(TXQ_READ + 4 * q));
	if ((r << 23) != (w << 23))
		v = REG32((q << 9) | (((w - 2) & 0xFF) << 1) | REG32(MAC_REGS));
	irq_restore();
	return v;
}
