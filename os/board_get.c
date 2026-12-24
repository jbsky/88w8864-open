/* board_get.c - board data accessors, open-source.
 *   bd_w0(r0, r1, out, set)    stock 0x17F1E \  (band, ch) passed packed in r0/r1 as
 *   bd_a0(r0, r1, out, set, k) stock 0x17F52  > by-value struct; range index, then the
 *   bd_w1(r0, r1, out, set)    stock 0x17F8A /  board table entry's 2 bytes into out
 *   bd_b0_bits(i, out)         stock 0x17FBC bits 0..5 of a board byte, out[3]=0xFF if none
 *   bd_l1(r0, r1, out, set) stock 0x18000  board table L1 entry of (band, ch) to out
 *   cfg_bd_flags()        stock 0x17AFE byte 0x18A8F
 *   cfg_8c / 8d / 8e   stock 0x17AEC / 0x17AF2 / 0x17AF8  board bytes
 *   cfg_1ca98()        stock 0x14A50  byte 0x1CA98
 *   bw_pair(a, b)      stock 0x14A56  *b = 7, *a = 3
 */
#include "os.h"

#define BAND(r0, r1)    (((r0) >> 16) | (((r1) & 0xFFFF) << 16))
#define CH(r1)          (((r1) >> 16) & 0xFF)

u32 bd_w0(u32 r0, u32 r1, volatile u8 *out, u32 set)
{
	u16 t;
	u32 i = pwr_band_idx(BAND(r0, r1), CH(r1), set);

	if (!bdt_w0_get(i, &t, set))
		return 0;
	out[0] = ((u8 *)&t)[0];
	out[1] = ((u8 *)&t)[1];
	return 1;
}

u32 bd_a0(u32 r0, u32 r1, volatile u8 *out, u32 set, u32 k)
{
	u16 t;
	u32 i = pwr_band_idx(BAND(r0, r1), CH(r1), set);

	if (!bdt_a0_get(i, &t, set, k))
		return 0;
	out[0] = ((u8 *)&t)[0];
	out[1] = ((u8 *)&t)[1];
	return 1;
}

u32 bd_w1(u32 r0, u32 r1, volatile u8 *out, u32 set)
{
	u16 t;
	u32 i = pwr_band_idx(BAND(r0, r1), CH(r1), set);

	if (!bdt_w1_get(i, &t, set))
		return 0;
	out[0] = ((u8 *)&t)[0];
	out[1] = ((u8 *)&t)[1];
	return 1;
}

u32 bd_b0_bits(u32 i, volatile u8 *out)
{
	u8 t;
	u32 k;

	if (!bdt_b0_get(i, &t)) {
		out[3] = 0xFF;
		return 0;
	}
	for (k = 0; k < 6; k++)
		out[k] = (t >> k) & 1;
	return 1;
}

u32 bd_l1(u32 r0, u32 r1, void *out, u32 set)
{
	u32 t, i = pwr_band_idx(r0, r1 & 0xFF, set);

	if (!bdt_l1_get(i, &t, set))
		return 0;
	os_memcpy(out, &t, 4);
	return 1;
}

u32 cfg_bd_flags(void)
{
	return REG8(0x18A8F);
}

u32 cfg_8c(void)
{
	return REG8(0x18A8C);
}

u32 cfg_8d(void)
{
	return REG8(0x18A8D);
}

u32 cfg_8e(void)
{
	return REG8(0x18A8E);
}

u32 cfg_1ca98(void)
{
	return REG8(0x1CA98);
}

void bw_pair(volatile u8 *a, volatile u8 *b)
{
	*b = 7;
	*a = 3;
}
