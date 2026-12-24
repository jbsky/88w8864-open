/* txpwr_brd.c - board TX power / gain tables into the RF, open-source.
 *   pwr_brd_load2(st)   stock 0x16CA8  per-chain words of board table W0 (RF regs
 *                       0x3BE.. 0x3E4), then the A0 table per (chain, set) into
 *                       the per-band RF register lists 0x18AA4 / 0x18AB4 (2.4 GHz:
 *                       5 consecutive regs for the active set, +5 for the other;
 *                       5 GHz: reg + set or reg - set + 3 by board byte 0x18A8F)
 */
#include "os.h"

void pwr_brd_load2(void *st)
{
	static const u16 w0r[4][2] = { { 958, 959 }, { 991, 992 }, { 993, 994 }, { 995, 996 } };
	u32 band = ST32(st, 0xE4), ch = REG8((u32)st + 0xDC);
	u32 r0 = band << 16, r1 = ((band >> 16) & 0xFFFF) | (ch << 16), k, s, j, sel;
	u8 v[2];

	for (k = 0; k < 4; k++)
		if (bd_w0(r0, r1, v, k)) {
			rf_wr(w0r[k][0], v[1]);
			rf_wr(w0r[k][1], v[0]);
		}
	if (band == 1) {
		sel = cfg_bd_flags() ? 1 : 0;
		for (s = 0; s < 2; s++)
			for (k = 0; k < 4; k++) {
				if (!bd_a0(r0, r1, v, k, s))
					continue;
				if (s == sel) {
					for (j = 0; j <= 4; j++) {
						rf_wr(H(0x18AA4 + 2 * k) + j, v[1]);
						rf_wr(H(0x18AAC + 2 * k) + j, v[0]);
					}
				} else {
					rf_wr(H(0x18AA4 + 2 * k) + 5, v[1]);
					rf_wr(H(0x18AAC + 2 * k) + 5, v[0]);
				}
			}
		return;
	}
	sel = cfg_bd_flags();
	for (s = 0; s < 4; s++)
		for (k = 0; k < 4; k++) {
			u32 a, b;

			if (!bd_a0(r0, r1, v, k, s))
				continue;
			a = H(0x18AB4 + 2 * k);
			b = H(0x18ABC + 2 * k);
			if (sel) {
				a = (a - s + 3) & 0xFFFF;
				b = (b - s + 3) & 0xFFFF;
			} else {
				a = (a + s) & 0xFFFF;
				b = (b + s) & 0xFFFF;
			}
			rf_wr(a, v[1]);
			rf_wr(b, v[0]);
		}
}
