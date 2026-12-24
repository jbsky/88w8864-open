/* ie_ht.c - beacon element patching and rate state init, open-source.
 *   ie_ht_set_a(b, x)   stock 0x8EDE  in the frame body b: HT operation (61) byte 4
 *                                     low 3 bits = x; then the vendor elements (221)
 *                                     after it of OUI type 52 get it at byte 8 / 9
 *   ie_ht_set_b(b, x)   stock 0x8F94  the same with byte 3 and 7 / 8
 *   rate_state_init(st) stock 0xF31A  rate tables to the MAC (errors counted at
 *                                     0xC0003124..), rate reset, management rate,
 *                                     pre-timing, MAC 0xA190 / 0xA2D8 / 0xA210 /
 *                                     0xA2D4 defaults
 */
#include "os.h"

static void ie_ht_set(const volatile u8 *b, u32 x, u32 o, u32 v0, u32 v1)
{
	volatile u8 *p = (volatile u8 *)ie_find(b, 61), *q;
	u32 v, alt = 0;

	if (!p)
		return;
	v = (p[o] & ~7u) | (x & 7);
	p[o] = v;
	q = (volatile u8 *)ie_find(p, 221);
	while (q) {
		if (q[5] == 52) {
			/* as stock: the second compare only runs when the first OUI matched */
			if (os_memcmp(q + 2, (const volatile u8 *)0xC0003083, 3))
				alt = 0;
			else if (os_memcmp(q + 2, (const volatile u8 *)0xC0003080, 3))
				alt = 1;
			q[alt ? v1 : v0] = v;
			return;
		}
		q = (volatile u8 *)ie_find(q + 2 + q[1], 221);
	}
}

void ie_ht_set_a(const volatile u8 *b, u32 x)
{
	ie_ht_set(b, x, 4, 8, 9);
}

void ie_ht_set_b(const volatile u8 *b, u32 x)
{
	ie_ht_set(b, x, 3, 7, 8);
}

u32 rate_state_init(void *st)
{
	u32 e = 0xC0003144 - 44;

	if (rt_cls_tbl_load() != 1)
		REG32(e + 12) += 1;
	if (rt_hw_tbl_load() != 1)
		REG32(e + 16) += 1;
	if (rt_tbl2_load() != 1)
		REG32(e + 20) += 1;
	rt_tbl_reset();
	rt_mgmt_word(st, 0);
	mac_pre_timing((u32)st);
	MAC(0x190) = 64;
	MAC(0x2D8) = 0;
	MAC(0x210) = 100;
	MAC(0x2D4) &= ~2u;
	return 1;
}
