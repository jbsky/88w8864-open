/* txreclaim.c - reclaim every in-flight TX buffer (queue reset), open-source.
 *   tx_reclaim_all()   stock 0xFAC2  for the 8 hardware queues: walk the done
 *                      ring between the read / write indexes (0xC0003168 / ..A0),
 *                      plus the slot at the write index, and free each buffer
 *                      (status 10) unless it is a still-pending state; then the
 *                      host ring 0x9B0..0x9BC the same way; mailbox errors 11 / 8
 *                      on pointers outside SQRAM.  As stock, the pointer register
 *                      carries over between the loops.
 */
#include "os.h"

#define SQ(p)   ((u32)((p) + 0x40000000) <= 0xC0000)
#define MAC0    REG32(MAC_REGS)

static void rel(u32 p)
{
	REG8(p + 94) = 0;
	*(volatile u16 *)(p + 88) = 10;
	buf_free(p);
}

static void rel_q(u32 p)
{
	if (REG32(p + 20) + 2 == 0 && *(volatile u16 *)(p + 88) == 5 && *(volatile u16 *)(p + 88) == 6)
		return;
	rel(p);
}

void tx_reclaim_all(void)
{
	u32 q, p = 0, r, w, i, a, lo, hi, cur, end;

	for (q = 0; q < 8; q++) {
		u32 ra = REG32(TXQ_READ + 4 * q), wa = REG32(TXQ_WRITE + 4 * q);

		i = REG32(ra);
		w = REG32(wa);
		while ((i << 23) != (w << 23)) {
			a = ((q << 9) | ((i & 0xFF) << 1)) | MAC0;
			r = REG32(a);
			if (!SQ(r))
				mbox_wait(11);
			else
				rel_q(r);
			i = (i + 2) & 0x1FF;
		}
		p = REG32(((i & 0xFF) | (q << 8)) | MAC0);
		if (SQ(p))
			rel_q(p);
		REG32(ra) = 0;
		REG32(wa) = 0;
	}
	lo = MAC(0x9B0);
	hi = MAC(0x9B4);
	cur = MAC(0x9B8);
	end = MAC(0x9BC);
	while (end != cur) {
		u32 v = REG32(cur);

		if (v)
			p = v | 0xC0000000;
		if (!SQ(p)) {
			mbox_wait(8);
		} else {
			p = (p & 0x10FFFFFC) | 0xC0000000;
			if (REG32(p + 20) + 2 != 0 ||
			    (*(volatile u16 *)(p + 88) > 3 && *(volatile u16 *)(p + 88) < 8))
				rel(p);
		}
		cur += 4;
		if (cur > hi)
			cur = lo;
	}
	MAC(0x9B8) = 0xC00B8100;
}
