/* rxreclaim.c - receive-side buffer reclaim / aging, open-source.
 *   rx_buf_reclaim()   stock 0x5172  step the 157 RX buffers of 0xC0004F6C; those
 *                      released get status 8 (counted); any -> RX thread event 32
 *   ps_buf_age()       stock 0x4CB6  for stations 1..63, the 5 per-TID power-save
 *                      queues: age each frame (u16 +92), expired ones (status 11)
 *                      are freed with their queue entry.  As stock, the walk stays
 *                      on a freed entry, and the TIM update is never reached.
 *   ba_flush(tid)      stock 0x142F6 flush a block-ack session: TX queue (tid
 *                      class >= 4) or the hardware reorder ring of class 0..3
 */
#include "os.h"

#define SQ(p)   ((u32)((p) + 0x40000000) <= 0xC0000)

void rx_buf_reclaim(void)
{
	u32 n = 0, i;

	irq_save();
	for (i = 0; i < 157; i++) {
		u32 p = REG32(0xC0004F6C + 4 * i);

		if (!SQ(p) || buf_ref(p))
			continue;
		REG8(p + 94) = 0;
		n++;
		REG8(p) = 0;
		*(volatile u16 *)(p + 88) = 8;
		REG32(RX_COUNTERS + 4) += 1;
	}
	irq_restore();
	if (n) {
		REG32(RX_COUNTERS) += 1;
		rom_q_91e(3, 32, 0, 0);
	}
}

void ps_buf_age(void)
{
	u32 k, j;

	for (k = 1; k < 64; k++) {
		u32 base = PEER_QUEUES + 92 * k, n = 0, m = 0;

		irq_save();
		for (j = 0; j < 5; j++, m++) {
			u32 s = REG32(base + 4 * j + 24);

			while (s) {
				u32 p = REG32(s), c = *(volatile u16 *)(p + 92);

				*(volatile u16 *)(p + 92) = c - 1;
				n++;
				if (c) {
					s = REG32(s + 4);
					continue;
				}
				p = REG32(s);
				REG8(p + 94) = 0;
				*(volatile u16 *)(p + 88) = 11;
				REG32(RX_COUNTERS + 44) += 1;
				buf_free(p);
				peer_q_unlink(k, s, j);
				buf_free(s);
			}
		}
		if (n && m == 4)
			tim_update_if(*(volatile u16 *)(base + 90), *(volatile u16 *)(base + 20), 0);
		irq_restore();
	}
}

void ba_flush(u32 tid)
{
	u32 c = REG8(0xC0004DC8 + tid), i, r, e, ra, wa, aa;

	if (c >= 4) {
		u32 t = BA_STREAMS + 1336 * tid;

		irq_save();
		if (REG8(t + 0x525)) {
			txq_flush(tid);
			REG8(t + 0x525) = 0;
			REG8(t + 0x524) = 0;
			for (i = 0; i < 6; i++) {
				REG8(t + 0x518 + i) = 0;
				REG8(t + 0x52D + i) = 0;
			}
		}
		irq_restore();
		return;
	}
	if (c < 2)
		aa = 0x8000AA70 + 256 * c;
	else if (c == 2)
		aa = 0x8000BC70;
	else
		aa = 0x8000BD70;
	ra = aa + 8;
	wa = aa + 12;
	if ((REG32(ra) << 23) != (REG32(wa) << 23)) {
		REG32(ra) = 0;
		REG32(wa) = 0;
	}
	r = REG32(aa);
	e = REG32(aa + 4);
	while (r != e) {
		u32 idx = ((r >> 2) & 0x3F) + 64 * c, a, b;

		ba_tbl_rd(idx, &a, &b);
		if (SQ(a) && !(b & 0x10000) && a) {
			ba_tbl_wr(idx, a, b | 0x10000);
			*(volatile u16 *)(a + 2) |= 1;
			REG8(a + 94) = 0;
			*(volatile u16 *)(a + 88) = 8;
			rx_stat_log((volatile u8 *)a);
			buf_free(a);
		}
		r = (r + 4) & 0x1FF;
		REG32(aa) = r;
	}
}
