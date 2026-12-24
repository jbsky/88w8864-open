/* txrm.c - TX queue removal, open-source.
 *   txq_remove(pkt, q, rel)   stock 0x139B4  unlink pkt from queue q (80-slot
 *                             ring, list head 0x500 / tail 0x504, count 0x520);
 *                             with rel, release it too (status 9, logged, buffer
 *                             freed) unless it is already in a done state 8..11
 */
#include "os.h"

/* stock 0x139B4: unlink pkt from queue q; with rel, also release it (counted,
 * status 9, logged, buffer freed) unless it is already in a done state 8..11 */
u32 txq_remove(u32 pkt, u32 q, u32 rel)
{
	u32 t = BA_STREAMS + 1336 * (u32)(s32)(s16)q, s, prev = 0;

	irq_save();
	for (s = REG32(t + 0x500); s; prev = s, s = REG32(s + 4)) {
		if (REG32(s) != pkt)
			continue;
		REG32(s + 12) = 0;
		if (REG32(t + 0x500) == s)
			REG32(t + 0x500) = REG32(s + 4);
		if (REG32(t + 0x504) == s)
			REG32(t + 0x504) = prev;
		if (prev)
			REG32(prev + 4) = REG32(s + 4);
		REG8(t + 0x520) -= 1;
		if (rel) {
			u32 p = REG32(s);

			if ((u32)(*(volatile u16 *)(p + 88) - 8) < 4) {
				REG32(0x18B94) += 1;
			} else {
				REG32(p + 84) = 0;
				*(volatile u16 *)(REG32(s) + 88) = 9;
				REG8(REG32(s) + 94) = 0;
				rx_stat_log((volatile u8 *)REG32(s));
				buf_free(REG32(s));
			}
		}
		irq_restore();
		return 1;
	}
	irq_restore();
	return 0;
}
