/* rf_chan2.c - channel programming steps of the 88W8864 radio, open-source.
 *   rf_pll_div(st, idx)  stock 0x10B9A  fractional-N PLL divider (CAU 0xA29..0xA2D)
 *   rf_freq_idx(f)       stock 0x12248  nearest entry of the frequency table
 *   rf_bandclk(sel)      stock 0x10D2A  band clock / MAC timing select
 *   rf_chains_tbl(st)    stock 0x12100  regfile table by number of RF chains
 *   rf_txcal(st)         stock 0x10DB6  per-channel calibration bytes -> regfile
 *   rf_80m_cfg(st)       stock 0xDFF2   80 MHz per-chain CAU values
 *   rf_post(st)          stock 0x10EE0  post channel-set steps
 */
#include "os.h"

/* 64-bit division, truncating like the ARM EABI ldivmod (no libgcc) */
static u64 udiv64(u64 n, u64 d)
{
	u64 q = 0, r = 0;
	int i;

	for (i = 63; i >= 0; i--) {
		r = (r << 1) | ((n >> i) & 1);
		if (r >= d) {
			r -= d;
			q |= 1ULL << i;
		}
	}
	return q;
}

static s64 sdiv64(s64 n, s64 d)
{
	int neg = (n < 0) != (d < 0);
	u64 q = udiv64(n < 0 ? -(u64)n : (u64)n, d < 0 ? -(u64)d : (u64)d);

	return neg ? -(s64)q : (s64)q;
}

#define G_REFSEL        ((volatile u8 *)0x187B8)  /* [0] valid, [1] ref clock index */
#define T_REFCLK        ((const volatile u16 *)0x186A8)  /* ref clock, 0.1 MHz units */

void rf_pll_div(void *st, u32 idx)
{
	TRACE(0x11);
	u32 band = ST32(st, ST_BAND);
	u32 f = ST32(st, ST_FREQ), ref;
	s64 num, q;
	int x, m, n;
	u32 s;

	if (!f)
		f = band == 1 ? ((const u16 *)0x19970)[((const u8 *)0x19854)[idx]]
			      : ((const u16 *)0x19954)[idx];
	else
		f &= 0xFFFF;
	if (!G_REFSEL[0]) {
		u32 r = REG32(0x80002000);

		G_REFSEL[0] = 1;
		G_REFSEL[1] = (r >> 3) & 3;
	}
	ref = T_REFCLK[G_REFSEL[1]];
	if (band == 1)
		ref = (ref << 1) & 0xFFFF;
	/* VCO = f * (2.4 GHz: 64, 5 GHz: 32); N.frac = VCO / (3 * ref) */
	num = 2 * (s64)(int)((band == 0 ? 32 : 16) * f);
	x = (int)sdiv64(sdiv64(num, ref), 3);
	m = x / 16 * 16;
	if (2 * (x - m) >= 16)
		m += 16;
	n = m / 16;
	q = sdiv64((s64)((u64)(num - (s64)(int)(n * ref * 48)) << 21), (s64)(int)(ref * 3));
	q = sdiv64(q + (q >= 0 ? 8 : -8), 16);
	if (q)
		q++;
	cau_write(0xA29, n & 0xFF);
	if ((u32)(n - 32) < 64)
		s = 3;
	else if ((u32)(n - 96) < 96)
		s = 2;
	else if ((u32)(n - 192) <= 320)
		s = 1;
	else
		s = 0;
	cau_write(0xA2A, (((n & 0x100) >> 1) | (s << 4)) & 0xFF);
	cau_write(0xA2B, ((u32)q & 0x3F0000) >> 16);
	cau_write(0xA2C, ((u32)q >> 8) & 0xFF);
	cau_write(0xA2D, (u32)q & 0xFF);
}

/* table of 90 (key, value) u32 pairs sorted by key */
#define T_FREQ ((const volatile u32 *)0x187BC)

u32 rf_freq_idx(u32 f)
{
	int lo = 0, hi = 89, mid;
	u32 k, k2;

	for (;;) {
		mid = (lo + hi) / 2;
		k = T_FREQ[2 * mid];
		if (k == f)
			break;
		if (k < f) {
			if (mid == 89)
				break;
			k2 = T_FREQ[2 * mid + 2];
			if (k2 <= f) {
				lo = mid + 1;
				continue;
			}
			if (f > (k + k2) >> 1)
				mid++;
			break;
		}
		if (mid == 0)
			break;
		k2 = T_FREQ[2 * mid - 2];
		if (k2 >= f) {
			hi = mid - 1;
			continue;
		}
		if (f < (k2 + k) >> 1)
			mid--;
		break;
	}
	return T_FREQ[2 * mid + 1];
}

void rf_bandclk(u32 sel)
{
	u32 v;

	MAC(0x2D0) &= ~0xC000;
	v = MAC(0x2D0);
	if (!sel) {
		MAC(0x2D0) = v | 0x8000;
		REG32(0x9000B0E4) = 0x05050005;
		REG32(0x9000B0E8) = 0x02020205;
		REG32(0x9000B0EC) = 0x00020505;
		REG32(0x800020D4) = 0x495;
	} else {
		MAC(0x2D0) = v | 0x4000;
		REG32(0x9000B0E4) = 0x09090009;
		REG32(0x9000B0E8) = 0x02020209;
		REG32(0x9000B0EC) = 0x00020909;
		REG32(0x800020D4) = 0x496;
	}
	MAC(0x2D0) |= 8;
	mac_tbl_clear();
}

static u32 popcount4(u32 n)
{
	return (n & 1) + ((n >> 1) & 1) + ((n >> 2) & 1) + ((n >> 3) & 1);
}

void rf_chains_tbl(void *st)
{
	u32 n = ST32(st, ST_ANT), k;

	k = (n == 0 || n >= 15) ? 4 : popcount4(n);
	if (k == 1) {
		if (!ST32(st, ST_WIDTH))
			rf_table(TBL(0x19D26));
	} else if (k == 2) {
		rf_table(TBL(0x19D2A));
	} else if (k == 3) {
		rf_table(TBL(0x19D46));
	}
	if (ST32(st, ST_BAND) == 1 && k == 1) {
		u32 ch = ST32(st, ST_CH);

		if (ch == 149) {
			REG32(0xA0004978) = 0x90;
			REG32(0xA00058D0) = 0xD0;
		} else if (ch == 153) {
			REG32(0xA0004978) = 0xB0;
		}
	}
}

void rf_txcal(void *st)
{
	u8 b[4];

	if (!rf_txpwr_lim(st, b))
		return;
	REG32(0xA0005428) = b[1];
	REG32(0xA000542C) = b[2];
	REG32(0xA0005430) = b[3];
	REG32(0xA0005434) = b[0];
}

#define T_80M ((const volatile u8 *)0x187A0)	/* 4 chains x (reg 0x12F, reg 0x131) */

void rf_80m_cfg(void *st)
{
	u32 i;

	if (ST32(st, ST_WIDTH) != 4)
		return;
	for (i = 0; i < 4; i++) {
		cau_write(0x12F + (i << 8), T_80M[2 * i]);
		cau_write(0x131 + (i << 8), T_80M[2 * i + 1]);
	}
}

int rf_post(void *st)
{
	u32 n;

	TRACE(0x12);
	rf_chains_tbl(st);
	n = ST32(st, ST_ANT);
	/* three-chain masks */
	if (n < 15 && ((1u << n) & ((1 << 7) | (1 << 11) | (1 << 13) | (1 << 14))) &&
	    ST32(st, ST_BAND) == 1 && ST32(st, ST_WIDTH) == 4)
		cau_table(TBL(0x1A92E));
	rf_txcal(st);
	if (ST32(st, ST_CB_80M))
		cau_table(TBL(0x1A4B6));
	rf_80m_cfg(st);
	return 1;
}
