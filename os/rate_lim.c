/* rate_lim.c - rate table init and per-station rate limits, open-source.
 *   rt_mode()                      stock 0x9D38  current mode bits (0 if off)
 *   rt_tbl_init()                  stock 0x9D94  multicast/management rate
 *                                                entries at SQRAM 0xC00B577C
 *   rt_limit(sta, idx, gi, bw)     stock 0x9EBA  A-MPDU length limit of a rate
 *   rate_slot_clr(e)       stock 0x9EA8   clear the rate slot words
 */
#include "os.h"

#define HT20_TIME	30	/* in units of 100 us */
#define RATEW(i)            REG32(RATE_WORDS + 4 * (i))

u32 rt_mode(void)
{
	u32 v = REG32(0x18C3C);

	if (!v)
		return v;
	return REG32(0xC00030D0 - 0x54 + 0x28) & 3;
}

/* (w & ~mask) + add, as the stock bic/add pairs */
static inline u32 fld(u32 w, u32 mask, u32 add)
{
	return (w & ~mask) + add;
}

void rt_tbl_init(void)
{
	u32 i, a, w;

	ROM_MEMCLR(RATE_WORDS, 0x20);
	RATEW(8) = 0;
	RATEW(9) = 0;
	RATEW(10) = 0;
	RATEW(11) = 0;
	ROM_MEMCLR(RATE_WORDS + 0x30, 0x2800);
	for (i = 0; i < 4; i++) {
		u32 v = rt_ant();

		REG8(RATE_WORDS + 8 * i + 3) = v;
	}
	RATEW(0) = fld(fld(fld(RATEW(0), 3, 1), 0x30, 0x10), 0x7F00, 0xF00);
	w = fld(RATEW(1), 0xF0000, 0x10000);
	RATEW(1) = w;
	a = (w >> 16) & 0xF;
	RATEW(2) = fld(fld(fld(RATEW(2), 3, 1), 0x30, 0x10), 0x7F00, 0xD00);
	w = fld(RATEW(3), 0xF0000, 0x20000);
	RATEW(3) = w;
	a += (w >> 16) & 0xF;
	RATEW(4) = fld(fld(RATEW(4), 3, 1), 0x30, 0x10) & ~0x7F00u;
	w = fld(RATEW(5), 0xF0000, 0x60000);
	RATEW(5) = w;
	a += (w >> 16) & 0xF;
	RATEW(6) = fld(RATEW(6) & ~0x33u, 0x7F00, 0x500);
	RATEW(7) = (RATEW(7) & ~0xF0000u) | (((0xF - a) & 0xF) << 16);
	for (i = 0; i < 2; i++) {
		u32 e = RATE_WORDS + 0x20 + 8 * i;

		REG8(e + 3) = rt_ant();
		REG32(e) &= ~0x8073u;
		REG32(e + 4) |= 0xF0000;
	}
	REG32(FIXED_RATE_TRIES) = 0xE;
	REG32(FIXED_RATE_ON) = 0;
	REG32(FIXED_RATE_LIST) = 1;
}

u32 rt_limit(u32 sta, u32 idx, u32 gi, u32 bw)
{
	u32 e = STA_TABLE + 276 * sta, m, v, lim;

	m = (1u << ((REG8(e + 0x2A) & 3) + 0xD)) - 1;
	v = *(volatile u16 *)(0x18FB4 + 2 * idx);
	if (!gi && v != 0xFFFFC)
		v >>= 1;
	/* 802.11n at 20 MHz.  The table is made for 1.5 ms at 40 MHz, and half of its bytes are as long here: 16 frames with 2 streams.  With the access of 2 ms of
	 * OpenWrt one such A-MPDU goes at a time, and less than half of the air is used. */
	if (bw == 1 && !gi) {
		u32 d = ((idx & 0x7F) << 8) | (bw & 3), t = HT20_TIME;

		v = ROM_UDIV(rt_kbps(&d) * t, 80);
	}
	if (v > m)
		v = m;
	if (ld32u(e + 0x3A) && bw == 2) {
		u32 d = ((idx & 0x7F) << 8) | ((gi & 3) << 4) | (bw & 3);

		lim = (1u << (((*(volatile u16 *)(e + 0x3C) >> 7) & 7) + 0xD)) - 0xA01;
		v = ROM_UDIV(rt_kbps(&d) * REG32(AIRTIME + 0x24), 1000) >> 3;
		if (lim > REG32(AIRTIME + 0x28))
			lim = REG32(AIRTIME + 0x28);
		if (v > lim)
			v = lim;
	}
	return v;
}

u32 rate_slot_clr(volatile u32 *e)
{
	e[1] = 0;
	e[2] = 0;
	e[3] = 0;
	e[4] = 0;
	e[6] = 0;
	e[8] = 0;
	return 1;
}
