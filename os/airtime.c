/* airtime.c - rate timing tables and per-station A-MPDU limits, open-source.
 *   tick_tbl_init(a, b, c, d0)   stock 0xAF20  per-rate airtime tick tables: 14
 *                                legacy (0x18EA8) and 24 x 2 HT (0x18EE0) entries
 *                                from rt_kbps of a rate word built on the caller's
 *                                r3 (d0: the stock keeps its stale upper bits)
 *   sta_ampdu_lim(sta)           stock 0x9F42  for each active TID bit of sta, the
 *                                rate's A-MPDU length limit to its BA queue
 */
#include "os.h"

void tick_tbl_init(u32 a, u32 b, u32 c, u32 d0)
{
	u32 d = d0 & ~0x43u, i;

	(void)a, (void)b, (void)c;
	for (i = 0; i < 14; i++) {
		d = bf(d, i, 8, 7);
		REG32(0x18EA8 + 4 * i) = i < 5 ? tick_count2(rt_kbps(&d)) : tick_count(rt_kbps(&d));
	}
	d = (d & ~3u) + 1;
	for (i = 0; i < 24; i++) {
		d = bf(d, i, 8, 7) & ~0x30u;
		REG32(0x18EE0 + 8 * i) = tick_count3(rt_kbps(&d));
		d = (d & ~0x30u) + 16;
		REG32(0x18EE0 + 8 * i + 4) = tick_count3(rt_kbps(&d));
	}
}

u32 sta_ampdu_lim(volatile u8 *sta)
{
	u32 i;

	if (!sta[578])
		return 0;
	for (i = 0; i < 4; i++) {
		u32 s, e, rw, m, bw = 0, v, t;

		if (!(sta[578] & (1u << i)))
			continue;
		s = *(volatile u32 *)sta;
		e = RATE_WORDS + 48 + 160 * s;
		rw = ld32u(STA_TABLE + 276 * s + 58) ? REG32(e + 96) : REG32(e + 32);
		m = REG32(CUR_WIDTH);
		if (m == 1 || m == 4) {
			u32 w = (REG32(e + 32) >> 4) & 3;

			if (m == 4 && w == 2)
				bw = 2;
			else if (w == 1)
				bw = 1;
		}
		v = rt_limit(s & 0xFF, (rw >> 8) & 0x7F, bw, rw & 3);
		t = tid_queue(i);
		if (t - 4 < 4)
			mac_e30_set(t, v);
	}
	return 1;
}
