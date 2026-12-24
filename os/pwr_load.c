/* pwr_load.c - runtime leaves, open-source.
 *   pwr_brd_load(st)            stock 0x16E48 per-chain TX power words from the board
 *                                             table (bd_w1) into RF regs 0x18AC4 / 0x18ACC
 *   tick_count(div)             stock 0xAE92  three ROM divisions, each quotient
 *                                             rounded up to a multiple of 4
 *   mac_ind_rd(a, b, out, n)    stock 0xF14E  indirect MAC read through 0xC14 / 0xC18
 *   fr_rate_desc(fr)            stock 0x3BAA  rate descriptor of a frame (+ deferred
 *                                             MAC 0xA194 kick)
 */
#include "os.h"

void pwr_brd_load(void *st)
{
	u32 band = ST32(st, 0xE4), ch = REG8((u32)st + 0xDC), i;
	u8 v[2];

	for (i = 0; i <= 3; i++) {
		if (!bd_w1(band << 16, ((band >> 16) & 0xFFFF) | (ch << 16), v, i))
			continue;
		rf_wr(*(volatile u16 *)(0x18AC4 + 2 * i), v[1]);
		rf_wr(*(volatile u16 *)(0x18ACC + 2 * i), v[0]);
	}

}

u32 tick_count(u32 div)
{
	u32 a = up4(ROM_UDIV(0xBB9F40, div)) + 0x51;
	u32 b = up4(ROM_UDIV(0x21340, div));

	return ROM_UDIV(0xB3B000, a + b + 0x24);
}

u32 mac_ind_rd(u32 a, u32 b, volatile u32 *out, u32 n)
{
	u32 i;

	while ((s32)MAC(0xC14) < 0)
		;
	MAC(0xC14) = a | ((b & 3) << 18) | 0x10000;
	while ((s32)MAC(0xC14) < 0)
		;
	for (i = 0; i < (n & 3); i++)
		out[i] = MAC(0xC18 + 4 * i);
	return 1;
}

void fr_rate_desc(volatile u32 *fr)
{
	u32 d = fr[1];
	u32 p = 0xC00B579C;

	if (((*(volatile u16 *)(d + 2) >> 2) & 3) != 2 || !(REG8(d + 6) & 1))
		p += 8;
	fr[0x2C / 4] = p;
	if (REG8(0x18AFD)) {
		MAC(0x194) |= 1;
		REG8(0x18AFD) = 0;
	}
	fr[0x1C / 4] &= ~0x1000u;
}
