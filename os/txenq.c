/* txenq.c - TX queue enqueue, open-source.
 *   txq_enqueue(pkt, q)   stock 0x1387E  put pkt in the first free of the 80
 *                         slots of queue q (ring from the queue's next index),
 *                         link it at the tail, count it, kick the TX thread
 *                         (event 0x80 << q) when the queue asks for it.
 *                         Returns 1 if queued, 0 if the queue is off or full
 *                         (per-AC drop counters in the MAC context).
 */
#include "os.h"

#define TXQ(q)          (BA_STREAMS + 1336 * (q))
#define AC_CTX(q)       (MAC_CTX + 44 * REG8(0x18D32 + (q)))

static u32 next80(u32 i)
{
	i += 1;
	return i - 80 * ROM_UDIV(i, 80);
}

u32 txq_enqueue(volatile u8 *pkt, u32 q)
{
	u32 t = TXQ(q), idx, n, s = 0;

	if (!REG8(t + 0x525)) {
		if (q < 8)
			REG32(AC_CTX(q) + 0x16C) += 1;
		return 0;
	}
	idx = REG8(t + 0x522);
	for (n = 0; n < 80; n++) {
		s = t + 16 * idx;
		if (!REG32(s + 12)) {
			REG32(s + 12) = 1;
			pkt[95] = 0;
			REG32(s) = (u32)pkt;
			REG32(s + 4) = 0;
			*(volatile u32 *)(pkt + 84) = 2;
			*(volatile u32 *)(pkt + 100) = REG32(CLOCK_US);
			break;
		}
		idx = next80(idx);
	}
	if (n == 80) {
		if (q < 8)
			REG32(AC_CTX(q) + 0x170) += 1;
		return 0;
	}
	REG8(t + 0x522) = next80(idx);
	if (!REG32(t + 0x500))
		REG32(t + 0x500) = s;
	else
		REG32(REG32(t + 0x504) + 4) = s;
	REG32(t + 0x504) = s;
	REG8(t + 0x520) += 1;
	if (REG32(BA_STATIONS + 4 * q))
		*(volatile u16 *)(REG32(BA_STATIONS + 4 * q) + 168) += 1;
	if (q < 8)
		REG32(AC_CTX(q) + 0x160) += 1;
	if (REG8(t + 0x526) == 1)
		rom_q_91e(3, 0x80u << q, 0, 0);
	return 1;
}
