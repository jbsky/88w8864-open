/* ratetbl.c - rate tables and per-BSS management rate, open-source.
 *   rt_tbl14_init()       stock 0x13100  14 rate entries (0x2E640 / +0x38) and their
 *                                        MAC copies (0x8000A100 / 0x8000B040)
 *   bss_mgmt_rate(id)     stock 0xB136   management / multicast rate words of BSS id
 */
#include "os.h"

#define T6(i)   REG32(0x2E640 + 4 * (i))
#define T7(i)   REG32(0x2E640 + 0x38 + 4 * (i))

u32 rt_tbl14_init(void)
{
	u32 i, r, c, w, v;

	for (i = 0; i < 14; i++) {
		r = *(volatile u16 *)(0x19208 + 0x3C + 2 * i);
		w = bf(T6(i), r, 16, 4) & ~0x3800000u;
		T6(i) = w;
		c = rt_cap_ok(0, r);
		w = bf(T6(i), c, 21, 2);
		T6(i) = w;
		w = (c & 4) ? w | 0x4000000 : w & ~0x4000000u;
		T6(i) = w;
		w = (c & 8) ? w | 0x8000000 : w & ~0x8000000u;
		T6(i) = w;
		MAC(0x100 + 4 * i) = w;
		v = bf(T7(i), rt_leg_cls(i), 0, 6);
		T7(i) = v;
		if (r < 5) {
			v = bf(T7(i), rt_leg_cls(i), 8, 6);
			T7(i) = v;
			v = bf(T7(i), rt_leg_cls(i), 16, 6);
			T7(i) = v;
		} else {
			v = (v & ~0x3F00u) + 0x1100;
			v = (v & ~0x3F0000u) + 0x120000;
			v = (v & ~0x3F000000u) + 0x12000000;
			T7(i) = v;
		}
		REG32(0x8000B040 + 4 * i) = v;
	}
	return 1;
}

u32 bss_mgmt_rate(u32 id)
{
	void *st = (void *)RADIO_STATE;
	u32 m = rt_mode() & 0xFF, s, idx, x, c, v;

	if (REG32(ERP_PROTECTION) || REG32(BSS_APMODE + 4 * id) == 1) {
		s = rt_word(st, 0);
		idx = 0;
	} else if (m == 2 || m == 3 || !REG32(0x18D50)) {
		s = rt_word(st, 5);
		idx = 5;
	} else {
		s = rt_word(st, 5);
		idx = 9;
	}
	rt_mgmt_word(st, idx);
	x = MAC(0x178);
	MAC(0x178) = (s & ~0x6000u) | (x & 0x6000);
	MAC(0x178 + 0x8D0) = s;
	MAC(0x178 + 0x9D0) = s;
	if (s & 3)
		c = rt_ht_cls((s >> 8) & 0x7F, 0);
	else
		c = rt_leg_cls((s >> 8) & 0x7F);
	REG32(0x8000BC48) = s;
	REG32(0x8000BD48) = s;
	v = 0x12121100 | (c & 0xFF);
	REG32(0x8000B000) = v;
	REG32(0x8000B004) = v;
	REG32(0x8000B008) = v;
	REG32(0x8000B00C) = v;
	REG32(0x8000B018) = v;
	REG32(0x8000B01C) = v;
	REG32(0x8000B020) = v;
	REG32(0x8000B024) = v;
	return v;
}
