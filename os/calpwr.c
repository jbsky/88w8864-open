/* calpwr.c - TX power calibration (per-rate power from the board tables), open-source.
 *   pwr_mode_cls(m)        stock 0x14B8E  bandwidth mode -> table class (0,1 / 2 / 3, 0xFF)
 *   pwr_interp(a, b, c, d, x) stock 0x14ADE  linear interpolation of a..b over
 *                          c..d at x, rounded to 1/8 (signed 16-bit, ROM sdiv)
 *   bd_pair_get(i, out)    stock 0x17430  board byte pair 0x18AD4: valid bit i -> *out
 *   bd_pair_get2(i, out)   stock 0x17B04  same through a local
 *   cau_r41_set(v)         stock 0x11B40  CAU bus mode 4 register 41 = v
 *   pa_bias_set(i)         stock 0x17B1C  register 41 from the board pair (default 160)
 *   cal_tbl_find(x)        stock 0x10D90  90-entry table 0x187BC: value of key x
 */
#include "os.h"

u32 pwr_mode_cls(u32 m)
{
	if (m == 0 || m == 1)
		return m;
	if (m == 4)
		return 2;
	if (m == 5)
		return 3;
	return 0xFF;
}

u32 pwr_interp(u32 a, u32 b, u32 c, u32 d, u32 x)
{
	s32 r;

	if (a == b || x == c)
		return a;
	if (x == d)
		return b;
	r = (s16)((u32)((s32)(s16)(b - a) * (s16)(x - c)) << 3);
	r = (s16)ROM_SDIV(r, (s16)(d - c));
	r = (s16)(r >= 0 ? r + 4 : r - 4);
	return (u32)(s32)(s16)(a + (r >> 3));
}

u32 bd_pair_get(u32 i, volatile u8 *out)
{
	u32 s = 0x18AD4;

	i &= 0xFF;
	if (i >= 2 || !(B(s + 2) & (1u << i)))
		return 0;
	*out = B(s + i);
	return 1;
}

u32 bd_pair_get2(u32 i, volatile u8 *out)
{
	volatile u32 t;

	if (!bd_pair_get(i, (volatile u8 *)&t))
		return 0;
	*out = (u8)t;
	return 1;
}

void cau_r41_set(u32 v)
{
	cau_write_m4(41, v);
}

void pa_bias_set(u32 i)
{
	volatile u32 t;

	if (!B(0x18A8C))
		return;
	if (!bd_pair_get2(i, (volatile u8 *)&t))
		t = 160;
	cau_r41_set((u8)t);
}

u32 cal_tbl_find(u32 x)
{
	u32 i;

	for (i = 0; i < 90; i++)
		if (W(0x187BC + 8 * i + 4) == x)
			return W(0x187BC + 8 * i);
	return 0;
}

/* board calibration data getters (tables 0x1CE7C / 0x1D0E8 / 0x1D1E4 / 0x1D4A4
 * with per-entry valid bits); 1 and *out when present, else 0 */

static u32 bit(u32 n)		/* 1 << n with the ARM register-shift rule */
{
	n &= 0xFF;
	return n >= 32 ? 0 : 1u << n;
}

u32 cal_grp_get(u32 a, void *out, u32 b)	/* stock 0x17530: 22-byte group */
{
	u32 t = BOARD_RANGES;

	if (a >= 7 || !(B(t + b + 616) & bit(a)))
		return 0;
	os_memcpy(out, (const void *)(t + 88 * a + 22 * b), 22);
	return 1;
}

u32 cal_h_get(u32 a, u32 b, u32 c, volatile u16 *out)	/* stock 0x175B0 */
{
	u32 t = 0x1D0E8;

	if (a >= 7 || b >= 4 || !(B(t + 4 * a + c + 224) & bit(b)))
		return 0;
	*out = *(volatile u16 *)(t + 32 * a + 8 * b + 2 * c);
	return 1;
}

u32 cal_w_get(u32 a, u32 b, u32 c, u32 d, volatile u32 *out)	/* stock 0x176BA */
{
	u32 k = (c - 4) & 0xFF, t, w;

	if (b == 0) {
		if (a >= 2 || k >= 21)
			return 0;
		t = 0x1D1E4;
		w = W(t + 16 * a + 4 * d + 672);
	} else if (b == 1) {
		if (a >= 7 || k >= 21)
			return 0;
		t = 0x1D4A4;
		w = W(t + 16 * a + 4 * d + 2352);
	} else {
		return 0;
	}
	if (!(w & bit(c - 4)))
		return 0;
	*out = W(t + 336 * a + 16 * k + 4 * d);
	return 1;
}

u32 cal_w0_get(u32 a, u32 b, u32 c, volatile u32 *out)	/* stock 0x17722 */
{
	u32 t, w;

	if (b == 0) {
		if (a >= 2)
			return 0;
		t = 0x1D1E4;
		w = W(t + 16 * a + 4 * c + 672);
	} else if (b == 1) {
		if (a >= 7)
			return 0;
		t = 0x1D4A4;
		w = W(t + 16 * a + 4 * c + 2352);
	} else {
		return 0;
	}
	if (!(w & 1))
		return 0;
	*out = W(t + 336 * a + 4 * c);
	return 1;
}

u32 cal_h2_get(u32 a, u32 b, u32 c, u32 d, u32 e, volatile u16 *out)	/* stock 0x1782C */
{
	u32 t, f;

	if (b == 0) {
		if (a >= 2 || c >= 4 || d >= 6)
			return 0;
		t = 0x1DF6C;
		f = B(t + 16 * a + 4 * c + e + 384);
	} else if (b == 1) {
		if (a >= 7 || c >= 4 || d >= 6)
			return 0;
		t = 0x1E10C;
		f = B(t + 16 * a + 4 * c + e + 1344);
	} else {
		return 0;
	}
	if (!(f & bit(d)))
		return 0;
	*out = *(volatile u16 *)(t + 192 * a + 48 * c + 8 * d + 2 * e);
	return 1;
}

u32 cal_h3_get(u32 a, u32 b, u32 c, volatile u16 *o3, volatile u16 *out)	/* stock 0x1794A */
{
	u32 t, p, v;

	if (b == 0) {
		if (a >= 2)
			return 0;
		t = 0x1DE44;
		if (!(B(t + c + 48) & bit(a)))
			return 0;
		p = t + 12 * c + 6 * a;
		v = t + 4 * c + 2 * a + 52;
	} else if (b == 1) {
		if (a >= 7)
			return 0;
		t = 0x1DE88;
		if (!(B(t + c + 168) & bit(a)))
			return 0;
		p = t + 42 * c + 6 * a;
		v = t + 14 * c + 2 * a + 172;
	} else {
		return 0;
	}
	o3[0] = *(volatile u16 *)p;
	o3[1] = *(volatile u16 *)(p + 2);
	o3[2] = *(volatile u16 *)(p + 4);
	*out = *(volatile u16 *)v;
	return 1;
}

/* stock 0x17B72: in the channel list tab[0..n), the entry equal to key, else
 * the neighbour pair whose table values bracket key's */
u32 ch_bracket(const volatile u8 *tab, u32 n, u32 key, volatile u8 *lo,
	       volatile u8 *hi, volatile u8 *ilo, volatile u8 *ihi)
{
	u32 i;

	for (i = 0; i < n; i = (i + 1) & 0xFF) {
		u32 v, a, b;

		if (tab[i] == key) {
			*lo = tab[i];
			*hi = tab[i];
			*ilo = i;
			*ihi = i;
			return 1;
		}
		if ((s32)i >= (s32)(n - 1))
			continue;
		v = cal_tbl_find(key);
		a = cal_tbl_find(tab[i]);
		b = cal_tbl_find(tab[i + 1]);
		if (v <= a || v >= b)
			continue;
		*lo = tab[i];
		*hi = tab[i + 1];
		*ilo = i;
		*ihi = i + 1;
		if (tab[i] - 183u <= 13 && tab[i + 1] >= 7 && tab[i + 1] <= 16)
			*hi = *hi + 200;
		return 1;
	}
	return 0;
}

u32 cal_seg_find(const volatile u8 *t, u32 x, volatile u8 *out)	/* stock 0x17C08 */
{
	u32 i, n = t[4];

	for (i = 0; i < n; i = (i + 1) & 0xFF)
		if (t[i + 18] <= x && t[i + 14] >= x) {
			*out = i;
			return 1;
		}
	return 0;
}

static u32 rdw(const u8 *p)
{
	return p[0] | (p[1] << 8) | (p[2] << 16) | ((u32)p[3] << 24);
}

static void wrw(u8 *p, u32 v)
{
	p[0] = v;
	p[1] = v >> 8;
	p[2] = v >> 16;
	p[3] = v >> 24;
}

/* stock 0x17C54: per-rate TX power of one chain from the board calibration
 * data.  The 20-byte request is passed by value (r0-r3 + one stack word):
 * [2..5] band, [6] channel, [8] power index, [9..12] path, [13..16] bw mode,
 * [17] reference channel (0xFF: formula).  out[0..2]: two power words and the
 * PA setting.  Transcribed branch for branch, including the stock return values. */
u32 pwr_cal(u32 w0, u32 w1, u32 w2, u32 w3, u32 w4, volatile u16 *out, u32 k)
{
	u8 s[20], grp[24], l52[4], b28[4], b8[4], b16[4], lo, hi, ilo, ihi, seg;
	u16 h20[3];
	u32 band, mode, cls, pidx, ch, pw, ref, path, pk, r0;

	wrw(s, w0);
	wrw(s + 4, w1);
	wrw(s + 8, w2);
	wrw(s + 12, w3);
	wrw(s + 16, w4);
	wrw(b16, 0);
	mode = rdw(s + 13);
	cls = pwr_mode_cls(mode);
	band = rdw(s + 2);
	if (band == 1 && !rdw(s + 9))
		wrw(s + 9, 1);
	ref = s[17];
	pw = s[8];
	if (ref == 0xFF) {
		u32 t = 0x18ADC + 8 * k, x;

		out[2] = W(t) + 2 * pw - 24;
		x = pw + ((s32)(pw * pw) >> 2) + W(t + 4);
		out[0] = x + 1;
		out[1] = x - 1;
		return 1;
	}
	ch = s[6];
	pidx = pwr_band_idx(band, ch, k);
	if (!cal_grp_get(pidx, grp, k))
		return 0;
	if (!ref) {
		if (pw > grp[7])
			s[8] = grp[7];
		else if (pw < grp[6])
			s[8] = grp[6];
	}
	path = rdw(s + 9);
	pk = path == 2 ? 1 : path;
	if (ref)
		r0 = cal_w0_get(pidx, pk & 0xFF, k, (volatile u32 *)l52);
	else
		r0 = cal_w_get(pidx, pk & 0xFF, s[8], k, (volatile u32 *)l52);
	if (!r0)
		return 0;
	if (path == 2) {
		if (mode == 1 || mode == 4) {
			u32 v = rf_chsel(ch, band, mode, mode) & 0xFF;

			s[6] = v;
			if (!band)
				s[6] = v + 1;
		}
		cal_h_get(pidx, cls, k, (volatile u16 *)b16);
	}
	if (ref) {
		u32 p6 = s[8], p9 = l52[0], r7 = pk & 0xFF, a, d, q1, q2, r2, r1, r3, v55;
		s32 x, r5, r8;

		wrw(b8, 0);
		if (!cal_h3_get(pidx, r7, k, (volatile u16 *)h20, (volatile u16 *)b8))
			return 0;
		x = (s16)(b8[0] | (b8[1] << 8));
		if (x == -1) {
			r5 = l52[1] + l52[2];
			r8 = l52[1] - l52[2];
		} else {
			r5 = (s16)(l52[2] + x);
			r8 = (s16)(x - l52[2]);
		}
		wrw(b28, 0);
		cal_h2_get(pidx, r7, 0, 0, k, (volatile u16 *)b28);
		if (!h20[0])
			h20[0] = 1;
		a = (s32)(s16)p6 * (s16)p6;
		d = (s16)h20[0];
		q1 = ROM_SDIV((s16)h20[1] * (s32)a, d);
		q2 = ROM_SDIV((s32)(s16)h20[2] * (s16)p6, d);
		r2 = b28[0] + b16[1];
		v55 = l52[3];
		r3 = (v55 & 0x7F) + ((p6 - p9) << 1);
		r2 += r3;
		l52[3] = (v55 & ~0x7Fu) | (r2 & 0x7F);
		r1 = b28[1] + b16[0];
		q2 += q1;
		r2 = r8 + q2 + r1;
		r0 = q2 + r5 + r1;
		out[0] = (s16)r0;
		out[1] = (s16)r2;
		out[2] = l52[3] & 0x7F;
		return l52[3] & 0x7F;
	}
	ch = s[6];
	{
		u8 l36, l40, l44, l48;

		if (!ch_bracket(grp + 8, grp[5], ch, &l48, &l44, &l40, &l36))
			return 0;
		if (!cal_seg_find(grp, s[8], &seg))
			return 0;
		if (!cal_h2_get(pidx, pk & 0xFF, seg, l40, k, (volatile u16 *)b28))
			return 0;
		if (l40 == l36)
			return 1;
		if (!cal_h2_get(pidx, pk & 0xFF, seg, l36, k, (volatile u16 *)b8))
			return 0;
		b28[0] = pwr_interp((u32)(s32)(signed char)b28[0], (u32)(s32)(signed char)b8[0], l48, l44, ch);
		b28[1] = pwr_interp((u32)(s32)(signed char)b28[1], (u32)(s32)(signed char)b8[1], l48, l44, ch);
		(void)lo; (void)hi; (void)ilo; (void)ihi;
	}
	return 1;
}

/* stock 0xEE40: build the 20-byte request for chain k of rate entry i at
 * power pw (band / channel / bw from the radio state st, path from the
 * board table 0x19188, reference channel / mode from b), run pwr_cal and
 * copy its three words to out.  The stock leaves five request bytes
 * uninitialised; pwr_cal never reads them (zero here). */
void pwr_entry(volatile u8 *st, u32 i, u32 k, u32 pw, volatile u16 *out, const volatile u8 *b)
{
	u8 s[20];
	u16 t[3];
	u32 j;

	for (j = 0; j < 20; j++)
		s[j] = 0;
	wrw(s + 2, W((u32)st + 228));
	s[6] = W((u32)st + 288);
	s[8] = pw;
	s[9] = B(0x19188 + 5 * i);
	wrw(s + 13, W((u32)st + 232));
	s[17] = b[3];
	s[18] = b[5];
	if (pwr_cal(rdw(s), rdw(s + 4), rdw(s + 8), rdw(s + 12), rdw(s + 16), (volatile u16 *)t, k)) {
		out[2] = t[2];
		out[0] = t[0];
		out[1] = t[1];
	}
}

/* stock 0x16FBC: per-rate TX power programming of the current channel - RF
 * chain mode, PA bias gate, power table, then for the 19 rate entries the
 * four chains' calibrated values into the CAU slots; per-chain offsets 5 / 13
 * for entries 17 / 18 */
u32 pwr_chan_apply(volatile u8 *st)
{
	u32 band = W((u32)st + 228), ch = W((u32)st + 288), mode = W((u32)st + 232);
	u32 sel = W((u32)st + 236), i, c;
	u8 bb[8];
	u16 tbl[19], v[4][3];

	rf_mode_cfg((void *)st, 0);
	if (band == 1) {
		if (!cfg_8d())
			return 1;
	} else if (band == 0) {
		if (!cfg_8e())
			return 1;
	}
	cau_bic(0x1B7, 0x80);
	cau_bic(0x2B7, 0x80);
	cau_bic(0x3B7, 0x80);
	cau_bic(0x4B7, 0x80);
	if (!cfg_8c())
		return 1;
	bd_b0_bits(W((u32)st + 228), bb);
	if (band == 1 && !bb[5])
		return 1;
	rf_mode_cfg((void *)st, bb[0]);
	pwr_tbl_get(band, ch, mode, sel);
	pwr_tbl_for((volatile u16 *)tbl, band, ch, mode, sel);
	tbl[16] = 19;
	c = rt_ht_cls(0, 1);
	tbl[17] = tbl[c];
	c = rt_vht_cls(0, 4, 0);
	tbl[18] = tbl[c];
	W(0x18AA0) = 0;
	B(VHT_CLASSES + 4) = 7;
	B(VHT_CLASSES + 9) = 11;
	B(VHT_CLASSES + 14) = 15;
	if (tbl[7] > 19) {
		B(VHT_CLASSES + 4) = 16;
		W(0x18AA0) = 1;
	}
	if (tbl[11] > 19) {
		B(VHT_CLASSES + 9) = 16;
		W(0x18AA0) = 1;
	}
	if (tbl[15] > 19) {
		B(VHT_CLASSES + 14) = 16;
		W(0x18AA0) = 1;
	}
	for (i = 0; i < 19; i++) {
		for (c = 0; c < 4; c++)
			pwr_entry(st, i & 0xFF, c, tbl[i], (volatile u16 *)v[c], bb);
		for (c = 0; c < 4; c++)
			cau_slot_set(i, 1u << c, (volatile u16 *)v[c]);
	}
	for (c = 0; c < 4; c++)
		cau_slot_add(17, 1u << c, 5);
	for (c = 0; c < 4; c++)
		cau_slot_add(18, 1u << c, 13);
	return 1;
}

u32 pa_bias_tick(volatile u8 *st)	/* stock 0x16FAE */
{
	pa_bias_set(W((u32)st + 228));
	return 1;
}
