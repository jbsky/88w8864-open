/* ba_slot.c - small runtime leaves, open-source.
 *   sta_slot_match(a1, id, slot, a2)   stock 0x13F36  slot (0xA7 * 8 bytes at
 *                                      0x2E6B0) holds MAC a1 (+0x518), id
 *                                      (+0x51F), valid (+0x525), MAC a2 (+0x52D)
 *   rt_rate_kbps(a, idx, sel, ht)      stock 0x1349E  rate of entry (a, idx)
 *                                      of the 12-byte table 0x194A8, x 1000
 *   ba_rx_frame(fr, k)                 stock 0xB5D4   QoS data frames to the
 *                                      BA stream k (stock 0xAE08)
 */
#include "os.h"

u32 sta_slot_match(const volatile u8 *a1, u32 id, u32 slot, const volatile u8 *a2)
{
	u32 e = BA_STREAMS + 8 * (u32)((s16)slot * 0xA7), i;

	for (i = 0; i < 6; i++)
		if (a1[i] != REG8(e + 0x518 + i))
			return 0;
	if (REG8(e + 0x51F) != id || !REG8(e + 0x525))
		return 0;
	for (i = 0; i < 6; i++)
		if (a2[i] != REG8(e + 0x52D + i))
			return 0;
	return 1;
}

u32 rt_rate_kbps(u32 a, u32 idx, u32 sel, u32 ht)
{
	u32 e = MAC_RATES + 12 * (a + 10 * idx), o, v;

	o = sel == 0 ? 0 : sel == 1 ? 3 : 6;
	v = REG8(e + o) | (REG8(e + o + 1) << 8);
	if (ht) {
		v = (29 * v) >> 7;
		if (a > 3)
			v -= 5;
	} else {
		v = (13 * v) >> 6;
	}
	if (!v)
		v = 1;
	return v * 1000;
}

u32 ba_rx_frame(u32 fr, u32 k)
{
	u32 t = (*(volatile u16 *)(REG32(fr + 4) + 2) >> 2) & 3;

	if (t != 2)
		return t;
	return tx_stat_acc((volatile u8 *)(STA_RATES + k * 0x254), (const volatile u8 *)fr);
}
