/* rf_cal.c - per-chain RF calibration of the first PLL pass, open-source.
 *   rf_cal_reset()                      stock 0xBFA8
 *   rf_cal_search(st, ch, pass, lvl, R, p_base, p_exp, p_ref)
 *                                       stock 0xB99C  gain search on one chain
 *   rf_cal_loop(st)                     stock 0xC028  both passes on 4 chains
 * The 32-bit division is the boot ROM routine (0xFFFF79FC, allowed).
 */
#include "os.h"

#define G_CAL           ((volatile u32 *)0x18764)	/* [8] base, [9] exp, [6..7] last */
#define T_CAL_EXP       ((volatile u32 *)0x1C498)	/* per chain */
#define T_CAL_REG       ((const volatile u32 *)0x18698)	/* per chain CAU base (| 0xA2) */

#define MEASURE         rf_measure

void rf_cal_reset(void)
{
	rf_wr(0x580, 1);
	rf_wr(0x204, rf_rd(0x204) & 0x7F);
	rf_wr(0xDD, rf_rd(0xDD) & 0xFD);
	rf_wr(0xDD, rf_rd(0xDD) | 2);
	rf_wr(0x5A, rf_rd(0x5A) | 0x80);
	rf_wr(0x7F, 0xFF);
	rf_wr(0x3B5, 0);
	rf_wr(0x3CC, 0);
	rf_wr(0x2D, 0xC0);
	rf_wr(0x2E, 0x10);
}

/* value scaled by 2^(x - y) (stock 0xE042) */
static u32 scale2(u32 v, u32 x, u32 y)
{
	return x >= y ? v << (x - y) : v >> (y - x);
}

static int iabs(int v)
{
	return v < 0 ? -v : v;
}

/* gain register of chain ch for pass 0 / 1 (as stock, incl. its quirks) */
static void gain_wr(void *st, u32 ch, u32 pass, u32 v)
{
	static const u16 r0[4] = { 0xA4A, 0xB4A, 0xC4A, 0xD4A };
	static const u16 r1[4] = { 0xAA2, 0xBA2, 0xCA2, 0xDA2 };
	u32 r;

	if (ch > 3)
		return;
	r = pass ? r1[ch] : r0[ch];
	if (pass && (ch & 1) && ST16(st, ST_CHAINS16) == 1)
		r -= 0x100;		/* single chain: B -> A, D -> C */
	cau_write(r, v);
}

static const u16 rd_gain[4] = { 0x497, 0x3CE, 0x3CF, 0x3D0 };
static const u16 rd_meas[4] = { 0x3C8, 0x48E, 0x491, 0x494 };

void rf_cal_search(void *st, u32 ch, u32 pass, u32 lvl, volatile u32 *R,
		   volatile u32 *p_base, volatile u32 *p_exp, volatile u32 *p_ref)
{
	u32 tmp, g = 0, best_g = 0, prev = 127, base, scale, k, v;
	u32 lo = 0, mid = 0, hi6 = 0, n_out;
	int best = 0, d;

	TRACE(0x40 | ch);
	rf_wr(0x498, 0x20);
	rf_wr(0x652, 0x80);
	rf_wr(0x3CB, lvl);
	rf_wr(0x4F, 0xA1);
	cau_write(0x155 + (ch << 8), 0xFF);
	cau_write(0x156 + (ch << 8), 0x39);
	cau_write(0x158 + (ch << 8), 0x10);
	cau_write(0x1B1 + (ch << 8), 1);
	for (k = 0; k < 4; k++)
		cau_write(0x1D4 + (k << 8), (cau_read(0x1D4 + (k << 8)) & 0xFC) | 4);
	rf_wr(0x17B, 0);
	rf_wr(0x179, 0xE0);
	delay(10000);
	v = rf_rd(0x3B9);
	rf_wr(0x3B9, pass ? v | 4 : v & 0xFB);
	/* initial gains */
	if (ch == 0) {
		cau_write(pass ? 0xAA2 : 0xA4A, 0x7F);
	} else if (ch == 1) {
		if (!pass) {
			cau_write(0x2FE, 0x4A);
			cau_write(0x2FF, 0x7F);
		} else {
			cau_write(ST16(st, ST_CHAINS16) == 1 ? 0xAA2 : 0xBA2, 0x7F);
		}
	} else if (ch == 2) {
		cau_write(0x3FE, pass ? 0xA2 : 0x4A);
		cau_write(0x3FF, 0x7F);
	} else if (ch == 3) {
		if (pass && ST16(st, ST_CHAINS16) == 1) {
			cau_write(0x3FE, 0xA2);		/* stock writes chain C here */
			cau_write(0x3FF, 0x7F);
		} else {
			cau_write(0x4FE, pass ? 0xA2 : 0x4A);
			cau_write(0x4FF, 0x7F);
		}
	}
	rf_wr(0x385, rf_rd(0x385) & 0x7F);
	rf_wr(0x10B, rf_rd(0x10B) | 0x80);
	rf_wr(0x3B5, 0);
	rf_wr(0x3CC, 0);
	if (ch < 4) {
		rf_wr(0x3B6, ch == 0 ? 0x10 : 0);
		rf_wr(0x3CD, ch == 0 ? 0 : 8 >> ch);
	}
	rf_wr(0x3B8, 0x38);
	delay(1000);
	MEASURE(ch, pass, 1, &G_CAL[8], &tmp);
	G_CAL[9] = tmp;
	T_CAL_EXP[ch] = tmp;
	base = G_CAL[8];
	if (!pass) {
		*p_base = base;
		*p_exp = G_CAL[9];
		scale = 1;
	} else {
		scale = ROM_UDIV(*p_base << 16, scale2(base, tmp, *p_exp));
	}
	rf_wr(0x3B7, 0x80);
	tmp = rf_rd(0x3B8);
	n_out = 0;
	while (!(tmp & 0x80)) {
		u32 n_in = 0;

		POLL_GUARD(n_out, 6, 2000);
		for (;;) {
			tmp = rf_rd(0x3B8);
			g = rf_rd(0x3B9);
			if ((tmp & 0x80) | (g & 0x10))
				break;
			POLL_GUARD(n_in, 7, 20000);
			delay(200);
		}
		delay(200);
		if (ch < 4) {
			g = rf_rd(rd_gain[ch]);
			hi6 = rf_rd(rd_meas[ch]);
			mid = rf_rd(rd_meas[ch] + 1);
			lo = rf_rd(rd_meas[ch] + 2);
		}
		g &= 0xFF;
		lo &= 0xFF;
		mid &= 0xF;
		hi6 &= 0x3F;
		v = lo + (mid << 8);
		G_CAL[6] = v;
		G_CAL[7] = hi6;
		v = scale2(v, hi6, G_CAL[9]);
		d = (int)(v - base);
		if (prev == 127) {
			best_g = prev;
			best = d;
		}
		if (iabs(d) <= iabs(best)) {
			best_g = prev;
			best = d;
			if (!pass)
				*p_ref = v;
		}
		prev = g;
		gain_wr(st, ch, pass, g);
		rf_wr(0x3B9, rf_rd(0x3B9) | 8);
		rf_wr(0x3B9, rf_rd(0x3B9) & 0xF7);
	}
	if (ch < 4)
		(void)rf_rd(rd_gain[ch]);
	R[2 * ch + pass] = best_g;
	gain_wr(st, ch, pass, best_g);
	rf_wr(0x3B7, 0);
	if (pass == 1) {
		u32 reg = T_CAL_REG[ch] | 0xA2, m, e;
		int dm, d0, dp;

		cau_write(reg, best_g - 1);
		MEASURE(ch, pass, 2, (volatile u32 *)&m, &e);
		dm = (int)(*p_ref - ((scale2(m, e, *p_exp) * scale) >> 16));
		cau_write(reg, best_g);
		MEASURE(ch, pass, 2, (volatile u32 *)&m, &e);
		d0 = (int)(*p_ref - ((scale2(m, e, *p_exp) * scale) >> 16));
		cau_write(reg, best_g + 1);
		MEASURE(ch, pass, 2, (volatile u32 *)&m, &e);
		dp = (int)(*p_ref - ((scale2(m, e, *p_exp) * scale) >> 16));
		if (iabs(dm) >= iabs(d0) && iabs(dp) >= iabs(d0))
			v = best_g;
		else
			v = iabs(dm) > iabs(dp) ? best_g + 1 : best_g - 1;
		cau_write(reg, v);
		R[2 * ch + 1] = cau_read(reg);
	}
	rf_wr(0x10B, rf_rd(0x10B) & 0x7F);
}

#define T_CAL_RES       ((volatile u32 *)0x1C4A8)	/* 4 chains x (pass 0, pass 1) */

void rf_cal_loop(void *st)
{
	volatile u32 base = 0, exp = 0, ref = 0;
	volatile u32 *R = T_CAL_RES;
	u32 c, a, b;

	TRACE(0x41);
	rf_cal_reset();
	for (c = 0; c < 4; c++) {
		u32 r = (0xA00 + (c << 8)) | 0x47;

		cau_write(r, cau_read(r) | 0x10);
		rf_cal_search(st, c, 0, 100, R, &base, &exp, &ref);
		rf_cal_search(st, c, 1, 100, R, &base, &exp, &ref);
		base = 0;
		exp = 0;
		ref = 0;
		cau_write(r, cau_read(r) & 0xEF);
		if (ST16(st, ST_CHAINS16) != 1)
			continue;
		if (c == 1 || c == 3) {
			u32 i = c == 1 ? 0 : 4;		/* chains A/B or C/D */

			a = R[i + 1];
			b = R[i + 3];
			if (a < b) {
				R[i + 3] = a;
				R[i + 2] = R[i + 2] - (b - a);
				cau_write(0xB4A + ((c - 1) << 8), R[i + 2]);
				cau_write(0xAA2 + ((c - 1) << 8), R[i + 3]);
			} else {
				R[i + 1] = a - (a - b);
				R[i] = R[i] - (a - b);
				cau_write(0xA4A + ((c - 1) << 8), R[i]);
				cau_write(0xAA2 + ((c - 1) << 8), R[i + 1]);
			}
		}
	}
}
