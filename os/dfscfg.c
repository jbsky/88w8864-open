/* dfscfg.c - radar detector set-up, board table helpers, open-source.
 *   cau_tbl_wr(p)       stock 0xE578   (reg, value) u16 pairs to the CAU bus until 0xFF,0xFF
 *   dfs_tbl_load()      stock 0x1677C  detector CAU tables (SQRAM 0xC0004E10 / 0xC0004E14)
 *   dfs_on()            stock 0x16792  pulse buffer 0xC00BAB2C, thresholds, enable (MAC 0xAF80.., 0xA544)
 *   dfs_off()           stock 0x167D6  disable, clear the pulse buffer
 *   dfs_cfg(w, t, a, x) stock 0x167F6  width class (16 / 48 / 64 MHz -> 1 / 2 / 3), timers, on
 *   dfs_start(w, u, x)  stock 0x1681C  dfs_cfg(w, 80000, 0, x)
 *   dfs_stop()          stock 0x16824  reload the tables, off
 *   bd_rec8_get(i, out) stock 0x17A1C  8-byte board record i of 0x1E6BC (valid bits +56)
 *   cal_h_clr()         stock 0x175E6  clear the board table 0x1D0E8 (252 bytes)
 *   dfs_tick()            stock 0x16B3E DFS poll: count, detect every [+32] ticks of
 *                                       MAC 0x600, re-arm MAC 0xF80, callback [+76]
 */
#include "os.h"

void cau_tbl_wr(const volatile u16 *p)
{
	for (;;) {
		u32 a = p[0], v = p[1];

		p += 2;
		if (a == 0xFF && v == 0xFF)
			return;
		cau_write(a, v);
	}
}

void dfs_tbl_load(void)
{
	cau_tbl_wr((const volatile u16 *)(DFS_STATE + 64));
	cau_tbl_load((const volatile u16 *)(DFS_STATE + 68));
}

void dfs_on(void)
{
	u32 v;

	MAC(0xF80) = 0;
	MAC(0xF88) = 0xC00BAB2C;
	MAC(0xF8C) = 10;
	MAC(0xF94) = 0;
	MAC(0xF98) = 5;
	if (W(DFS_STATE + 28) == 2) {
		B(DFS_STATE) = 64;
		v = 0x1001;
	} else {
		B(DFS_STATE) = 48;
		v = 0x1C01;
	}
	MAC(0xF80) = v;
	MAC(0x544) |= 24;
}

void dfs_off(void)
{
	MAC(0xF80) &= ~1u;
	MAC(0x544) &= ~24u;
	os_memclr((void *)0xC00BAB2C, 640);
}

void dfs_cfg(u32 w, u32 t, u32 a, u32 x)
{
	(void)x;
	if (w == 48)
		W(DFS_STATE + 28) = 2;
	else if (w == 64)
		W(DFS_STATE + 28) = 3;
	else
		W(DFS_STATE + 28) = 1;
	W(DFS_STATE + 76) = a;
	W(DFS_STATE + 32) = t;
	dfs_on();
}

void dfs_start(u32 w, u32 u, u32 x)
{
	(void)u;
	dfs_cfg(w, 80000, 0, x);
}

void dfs_stop(void)
{
	dfs_tbl_load();
	dfs_off();
}

u32 bd_rec8_get(u32 i, volatile u8 *out)
{
	u32 t = BOARD_LIMITS, k;

	if (i >= 7 || !(B(t + 56) & (1u << i)))
		return 0;
	for (k = 0; k < 8; k++)
		out[k] = B(t + 8 * i + k);
	return 1;
}

void cal_h_clr(void)
{
	os_memclr((void *)0x1D0E8, 252);
}

u32 dfs_tick(void)
{
	u32 r = 0, cb;

	REG32(DFS_STATE + 4) += 1;
	if (REG32(CLOCK_US) - REG32(DFS_STATE + 72) > REG32(DFS_STATE + 32))
		r = dfs_detect((void *)RADIO_STATE);
	MAC(0xF80) &= ~1u;
	MAC(0xF80) |= 1;
	REG32(DFS_STATE + 72) = REG32(CLOCK_US);
	cb = REG32(DFS_STATE + 76);
	if (cb)
		((void (*)(u32))cb)(r);
	return r;
}
