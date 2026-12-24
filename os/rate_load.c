/* rate_load.c - rate table loads into the MAC (indirect writes), open-source.
 *   rt_hw_tbl_load()        stock 0x13442  3 x 10 + 33 rate entries (12 B each,
 *                                          0x194A8) to MAC table 1
 *   rt_cls_tbl_load()       stock 0x13518  (and 0x1349A, a b.w to it) rate classes
 *                                          to MAC table 0
 *   rt_tbl_reset()     stock 0x131D8 MAC rate words to 0x2E640, then 14-entry table
 */
#include "os.h"

u32 rt_hw_tbl_load(void)
{
	u32 g, k;

	for (g = 0; g < 3; g++)
		for (k = 0; k < 10; k++)
			if (!mac_ind_wr(16 * g + k, 1, (const volatile u32 *)(MAC_RATES + 12 * (10 * g + k)), 3))
				return 0;
	for (k = 0; k < 33; k++)
		if (!mac_ind_wr(64 + k, 1, (const volatile u32 *)(MAC_RATES + 360 + 12 * k), 3))
			return 0;
	return 1;
}

u32 rt_cls_tbl_load(void)
{
	u32 g, k, v;

	for (g = 0; g < 3; g++)
		for (k = 0; k < 10; k++) {
			u32 a = rt_vht_cls(k, 1, g), b = rt_vht_cls(k, 4, g);

			v = rt_vht_cls(k, 0, g) | a << 8 | b << 16;
			if (!mac_ind_wr(16 * g + k, 0, &v, 1))
				return 0;
		}
	for (k = 0; k < 33; k++) {
		u32 a = rt_ht_cls(k, 1);

		v = rt_ht_cls(k, 0) | a << 8;
		if (!mac_ind_wr(64 + k, 0, &v, 1))
			return 0;
	}
	return 1;
}

u32 rt_tbl_reset(void)
{
	u32 i;

	ROM_MEMCLR(0x2E640, 56);
	for (i = 0; i < 14; i++)
		REG8(0x2E640 + 4 * i) = MAC(0x100 + 4 * i);
	return rt_tbl14_init();
}
