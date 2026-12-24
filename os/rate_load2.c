/* rate_load2.c - rate table to the MAC (table 2), open-source.
 *   rt_tbl2_load()   stock 0x132FA (and 0x1343C, which jumps to it): 132 legacy/HT
 *                    entries then 3 x 80 VHT entries, each two words from the
 *                    template at 0x19218 with the rate code (via the index tables
 *                    0x19220 / 0x19230 -> 0x19244), guard class, capability byte
 *                    (rt_cap_ok) and duplicated low nibble; MAC indirect writes.
 */
#include "os.h"

static u32 put(u32 a, u32 code, u32 g)
{
	u32 b[2];

	b[0] = REG32(0x19218);
	b[1] = REG32(0x1921C);
	b[0] = (b[0] & ~(0x7Fu << 8)) | ((code & 0x7F) << 8);
	b[0] = (b[0] & ~0x30u) | ((g & 3) << 4);
	((u8 *)b)[3] = rt_cap_ok(0, (b[0] >> 8) & 0x7F);
	code = (b[0] >> 8) & 0x7F;
	b[1] = (b[1] & ~0xFFu) | (code & 0xF) | ((code & 0xF) << 4);
	return mac_ind_wr(a, 2, b, 2);
}

u32 rt_tbl2_load(void)
{
	u32 i, s, k;

	for (i = 0; i < 132; i++)
		if (!put(i, H(0x19244 + 2 * H(0x19220 + 2 * ((i >> 2) & 7))), (i & 3) > 1))
			return 0;
	for (s = 0; s < 3; s++)
		for (k = 0; k < 80; k++) {
			u32 a = 256 + 128 * s + k, m = a & 7, idx = (((a >> 3) & 0xF) + s) & 0xFFFF;

			if (idx > 9)
				idx = 9;
			if (!put(a, H(0x19244 + 2 * H(0x19230 + 2 * idx)), m > 3 ? 2 : m > 1 ? 1 : 0))
				return 0;
		}
	return 1;
}
