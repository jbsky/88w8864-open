/* rfmode.c - RF chain mode configuration, open-source.
 *   rf_mode_cfg(st, m)   stock 0x11B4E  CAU register 17 = 3, then for mode 1
 *       clear / mode 0 set the per-chain enable bits (regs 94 / 95 in bus mode
 *       4; 0x1DA.. / 0x19E.. / 0xA20.. in steps of 0x100), and for two or more
 *       chains (st u16 +10) the multi-chain settings, else clear bit 2 of
 *       0x19F.. .  Same order of accesses as stock.
 */
#include "os.h"

static void each4(u32 base, u32 v, u32 set)
{
	u32 k;

	for (k = 0; k < 4; k++) {
		if (set)
			cau_orr8(base + 0x100 * k, v);
		else
			cau_bic(base + 0x100 * k, v);
	}
}

void rf_mode_cfg(void *st, u32 m)
{
	cau_write(17, 3);
	if (m == 1) {
		cau_m4_bic(94, 0x44);
		cau_m4_bic(95, 0x44);
		each4(0x1DA, 8, 0);
		each4(0x19E, 2, 0);
		each4(0xA20, 16, 0);
	} else if (m == 0) {
		cau_m4_orr(94, 0x44);
		cau_m4_orr(95, 0x44);
		each4(0x1DA, 8, 1);
		each4(0x19E, 2, 1);
		each4(0xA20, 16, 1);
	}
	if (*(volatile u16 *)((u32)st + 10) < 2) {
		each4(0x19F, 4, 0);
		return;
	}
	each4(0x19F, 4, 1);
	each4(0xA66, 32, 0);
	each4(0x1B2, 56, 0);
	each4(0x1B2, 16, 1);
	each4(0x1C7, 56, 0);
	each4(0x1C7, 16, 1);
	each4(0x196, 7, 0);
	each4(0x196, 2, 1);
}
