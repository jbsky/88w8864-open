/* board_rec.c - 88W8864 board-data record handlers, open-source.
 *
 * Each record of the board data (EEPROM or host copy) is read whole into a
 * local buffer, accepted only if its byte sum over min(record length, size)
 * is 1, then dispatched into the board-data tables (board_tbl.c).
 * Record layout: +2 u16 length, +8 set/flags byte (set = high nibble), ...
 *   rec_type_2f  stock 0x1509C   rec_type_30  0x150FC   rec_type_2a  0x15158
 *   rec_type_34  0x15808         rec_type_35  0x1589A   rec_type_3a  0x1591A
 *   rec_type_3b  0x159A2         rec_type_3d  0x15A28   rec_type_3f  0x15A8C
 *   rec_type_41  0x15B38         rec_type_42  0x15BDC
 * The record count of the multi-entry records is the board-data header byte
 * 0x18A90.
 */
#include "os.h"

#define BD_COUNT	REG8(0x18A90)
#define BD_FLAGS	REG8(0x18A8F)
#define B16(p, o)	(*(u16 *)((u8 *)(p) + (o)))
#define CLEAR(p, n)	(((void (*)(void *, u32))ROM_MEMCLR)(p, n))	/* on the stack: the compiler must see a pointer */

static u32 rec_load(u32 x, u32 off, u8 *b, u32 n)
{
	u32 len;

	CLEAR(b, n);
	bd_read(x, (u32 *)b, off, n);
	len = B16(b, 2);
	return bd_csum_ok(b, len < n ? len : n);
}

u32 rec_type_2f(u32 x, u32 off)
{
	u32 w[5];
	u8 *b = (u8 *)w;

	if (!rec_load(x, off, b, 0x14))
		return 0;
	bdt_l1_set(bd_set_idx(0, 0), (u32 *)(b + 0xC), b[8] >> 4);
	bdt_l1_set(bd_set_idx(0, 1), (u32 *)(b + 0x10), b[8] >> 4);
	return 1;
}

u32 rec_type_30(u32 x, u32 off)
{
	u32 w[8], i;
	u8 *b = (u8 *)w;

	if (!rec_load(x, off, b, 0x20))
		return 0;
	for (i = 0; i < 5; i++)
		bdt_l1_set(bd_set_idx(1, i), (u32 *)(b + 0xC + 4 * i), b[8] >> 4);
	return 1;
}

u32 rec_type_2a(u32 x, u32 off)
{
	u32 w[0x44 / 4], i, k, len, r;
	u8 *b = (u8 *)w, t[8] = { 0 }, *e;

	CLEAR(b, 0x44);
	bd_read(x, w, off, 0x44);
	len = B16(b, 2);
	if (len > 0x44)
		len = 0x44;
	if (!bd_csum_ok(b, len))
		return 0;
	r = (len - 8) & 0xFFFF;
	for (i = 0; i < 5 && r >= 12; i++, r = (r - 12) & 0xFFFF) {
		e = b + 12 * i;
		t[0] = e[8];
		t[2] = e[10];
		t[3] = e[11];
		t[4] = e[13];
		t[5] = e[19];
		t[6] = e[14];
		t[7] = e[18];
		switch (e[8] & 0xF) {
		case 0:
			bdt_q1_set(bd_set_idx(0, 0), t, 0);
			break;
		case 1:
			bdt_q1_set(bd_set_idx(1, e[8] >> 4), t, 0);
			break;
		case 2:
			for (k = 0; k < 7; k++)
				bdt_q1_set(k, t, 0);
			return 1;
		}
	}
	return 1;
}

static u32 rec_wtbl(u32 x, u32 off, u32 (*set)(u32, const u16 *, u32), int flags)
{
	u32 w[5], i;
	u8 *b = (u8 *)w;

	if (!rec_load(x, off, b, 0x14))
		return 0;
	if (b[9] & 1)
		set(bd_set_idx(0, 0), (u16 *)(b + 0xA), b[8] >> 4);
	if (b[9] & 2)
		for (i = 0; i < 4; i++)
			set(bd_set_idx(1, i), (u16 *)(b + 0xC + 2 * i), b[8] >> 4);
	if (flags)
		BD_FLAGS = (b[9] & 1) | ((b[9] >> 1) & 1);
	return 1;
}

u32 rec_type_34(u32 x, u32 off)
{
	return rec_wtbl(x, off, bdt_w1_set, 1);
}

u32 rec_type_35(u32 x, u32 off)
{
	return rec_wtbl(x, off, bdt_w0_set, 0);
}

u32 rec_type_3a(u32 x, u32 off)
{
	u32 w[0x48 / 4], i, idx;
	u8 *b = (u8 *)w, *e;

	if (!rec_load(x, off, b, 0x48))
		return 0;
	for (i = 0; i < BD_COUNT; i = (i + 1) & 0xFF) {
		e = b + 16 * i;
		idx = bd_set_idx(0, e[9]);
		bdt_k_set(idx, 0, e[8] >> 4, (u16 *)(e + 0xA), 0xFFFFFFFF);
		bdt_k_set(idx, 1, e[8] >> 4, (u16 *)(e + 0x12), 0xFFFFFFFF);
	}
	return 1;
}

u32 rec_type_3b(u32 x, u32 off)
{
	u32 w[0x88 / 4], i, k;
	u8 *b = (u8 *)w, *e;

	if (!rec_load(x, off, b, 0x88))
		return 0;
	for (i = 0; i < BD_COUNT; i = (i + 1) & 0xFF)
		for (k = 0; k < 4; k++) {
			e = b + 32 * i + 8 * k;
			bdt_k_set(bd_set_idx(1, e[9] & 0xF), 1, e[8] >> 4, (u16 *)(e + 0xA),
				  0xFFFFFFFF);
		}
	return 1;
}

u32 rec_type_3d(u32 x, u32 off)
{
	u32 w[0x34 / 4], i;
	u8 *b = (u8 *)w;

	if (!rec_load(x, off, b, 0x34))
		return 0;
	bdt_limit_set(bd_set_idx(0, 0), b + 0xC);
	for (i = 0; i < 4; i++)
		bdt_limit_set(bd_set_idx(1, i), b + 0x14 + 8 * i);
	return 1;
}

u32 rec_type_3f(u32 x, u32 off)
{
	u32 w[0x24 / 4], i, k, idx;
	u8 *b = (u8 *)w;

	if (!rec_load(x, off, b, 0x24))
		return 0;
	if (b[9] & 1) {
		idx = bd_set_idx(0, 0);
		for (k = 0; k < 4; k++)
			bdt_a0_set(idx, (u16 *)(b + 0xC + 2 * k), b[8] >> 4, k);
	}
	if (b[9] & 2)
		for (i = 0; i < 4; i++) {
			idx = bd_set_idx(1, i);
			for (k = 0; k < 2; k++)
				bdt_a0_set(idx, (u16 *)(b + 4 * i + 0x14 + 2 * k), b[8] >> 4, k);
		}
	return 1;
}

u32 rec_type_41(u32 x, u32 off)
{
	u32 w[0x4C / 4], i, idx;
	u16 t[3];
	u8 *b = (u8 *)w, *e;

	if (!rec_load(x, off, b, 0x4C))
		return 0;
	t[0] = B16(b, 0xA);
	for (i = 0; i < BD_COUNT; i = (i + 1) & 0xFF) {
		e = b + 16 * i;
		idx = bd_set_idx(0, e[0xD] & 0xF);
		t[1] = B16(e, 0x10);
		t[2] = B16(e, 0x12);
		bdt_k_set(idx, 0, e[0xC] >> 4, t, (u32)(s32)(s16)B16(e, 0xE));
		t[1] = B16(e, 0x18);
		t[2] = B16(e, 0x1A);
		bdt_k_set(idx, 1, e[0xC] >> 4, t, (u32)(s32)(s16)B16(e, 0xE));
	}
	return 1;
}

u32 rec_type_42(u32 x, u32 off)
{
	u32 w[0x8C / 4], i, k;
	u16 t[3];
	u8 *b = (u8 *)w, *e;

	if (!rec_load(x, off, b, 0x8C))
		return 0;
	t[0] = B16(b, 0xA);
	for (i = 0; i < BD_COUNT; i = (i + 1) & 0xFF)
		for (k = 0; k < 4; k++) {
			e = b + 32 * i + 8 * k;
			t[1] = B16(e, 0x10);
			t[2] = B16(e, 0x12);
			bdt_k_set(bd_set_idx(1, e[0xD] & 0xF), 1, e[0xC] >> 4, t,
				  (u32)(s32)(s16)B16(e, 0xE));
		}
	return 1;
}

/* 0x14BAA: 2.4 GHz band record - channel list (channel 14 kept apart as a
 * second range), frequency ranges, per-chain/rate power words */
u32 rec_band2g(u32 x, u32 off)
{
	u32 w[0x5C / 4], rng0[6], rng1[6], z, f;
	u8 *b = (u8 *)w, ch[8] = { 0 };
	u32 i, n = 0, n_ch, has14 = 0, at14 = 5, sel, idx0, idx1, j;
	u8 *r0 = (u8 *)rng0, *r1 = (u8 *)rng1;

	if (!rec_load(x, off, b, 0x5C))
		return 0;
	sel = b[0] == 0x25;
	n_ch = b[0xD] < 6 ? b[0xD] : 6;
	for (i = 0; i < n_ch; i = (i + 1) & 0xFF) {
		if (b[0xE + i] == 14) {
			has14 = 1;
			at14 = i;
			break;
		}
		ch[n] = b[0xE + i];
		n = (n + 1) & 0xFF;
	}
	idx0 = bd_set_idx(0, 0);
	idx1 = bd_set_idx(0, 1);
	if (!pwr_rng_get(idx0, r0, b[9]))
		CLEAR(r0, 0x18);
	r0[4] = 4;
	r0[5] = n_ch - (has14 ? 1 : 0);
	os_memcpy(r0 + 8, ch, (n_ch - (has14 ? 1 : 0)) & 0xFF);
	bdt_range_set(idx0, r0, b[9]);
	if (has14) {
		if (!pwr_rng_get(idx1, r1, b[9]))
			CLEAR(r1, 0x18);
		r1[4] = 4;
		r1[5] = 1;
		r1[8] = 14;
		bdt_range_set(idx1, r1, b[9]);
	}
	bdt_b1_set(0, b + 0xB);
	f = (b[0xA] >> 6) & 1;
	bdt_b0_set(0, (u8 *)&f);
	for (j = 0; j < 4; j++)
		for (i = 0; i < n_ch; i = (i + 1) & 0xFF) {
			const u16 *v = (const u16 *)(b + 12 * j + 2 * i + 0x1C);

			if (has14 && i == at14)
				bdt_h_set(idx1, sel, j, 0, b[9], v);
			else
				bdt_h_set(idx0, sel, j, (i > at14 ? i - 1 : i) & 0xFF, b[9], v);
		}
	bdt_w0_set(idx0, (u16 *)(b + 0x4C), b[9]);
	z = 0;
	bdt_e_set(idx0, 0, b[9], (u16 *)&z);
	bdt_e_set(idx0, 1, b[9], (u16 *)&z);
	if (has14) {
		bdt_w0_set(idx1, (u16 *)(b + 0x4E), b[9]);
		z = 0;
		bdt_e_set(idx1, 0, b[9], (u16 *)&z);
		bdt_e_set(idx1, 1, b[9], (u16 *)&z);
	}
	return 1;
}

/* 0x14DCA: 5 GHz band record - up to 5 sub-bands, each with its channel
 * list, frequency range and per-chain/rate power words */
u32 rec_band5g(u32 x, u32 off)
{
	u32 w[0xCC / 4], rng[6], z, f;
	u8 *b = (u8 *)w, idx[8], *r = (u8 *)rng;
	u32 i, nb, pos = 0, tot, j, seg, m, cnt;

	if (!rec_load(x, off, b, 0xCC))
		return 0;
	nb = b[0xE] < 5 ? b[0xE] : 5;
	for (i = 0; i < nb; i = (i + 1) & 0xFF) {
		idx[i] = bd_set_idx(1, i);
		if (!pwr_rng_get(idx[i], r, b[9]))
			CLEAR(r, 0x18);
		r[4] = 4;
		cnt = b[0xF + i] > 6 ? 6 : b[0xF + i];
		r[5] = cnt;
		os_memcpy(r + 8, b + pos + 0x14, cnt & 0xFF);
		bdt_range_set(idx[i], r, b[9]);
		pos = (r[5] + pos) & 0xFF;
	}
	tot = pos;
	bdt_b1_set(1, b + 0xB);
	f = (b[0xA] >> 6) & 1;
	bdt_b0_set(1, (u8 *)&f);
	for (j = 0; j < 4; j++) {
		seg = 0;
		m = 0;
		for (i = 0; i < tot; i = (i + 1) & 0xFF) {
			bdt_h_set(idx[seg], 1, j, m, b[9], (u16 *)(b + 32 * j + 2 * i + 0x24));
			m = (m + 1) & 0xFF;
			cnt = b[0xF + seg] > 6 ? 6 : b[0xF + seg];
			if (cnt == m) {
				seg = (seg + 1) & 0xFF;
				m = 0;
			}
		}
	}
	for (i = 0; i < nb; i = (i + 1) & 0xFF) {
		bdt_w0_set(idx[i], (u16 *)(b + 8 * i + 0xA4), b[9]);
		z = 0;
		bdt_e_set(idx[i], 0, b[9], (u16 *)&z);
		bdt_e_set(idx[i], 1, b[9], (u16 *)&z);
	}
	return 1;
}

/* 0x14F6A: per-sub-band rate power record - frequency range bounds, 4 chain
 * bytes, then up to 21 rate entries (index, 3 bytes) */
u32 rec_subband_rates(u32 x, u32 off)
{
	u32 w[0x74 / 4], rng[6], band, idx, k, found = 0;
	u8 *b = (u8 *)w, *r = (u8 *)rng, *e;

	if (!rec_load(x, off, b, 0x74))
		return 0;
	band = b[0xA];
	if (band >= 2 || (band == 0 && b[0xB] >= 2) || (band == 1 && b[0xB] >= 5))
		return 0;
	idx = bd_set_idx(band, b[0xB]);
	if (!pwr_rng_get(idx, r, b[9]))
		CLEAR(r, 0x18);
	B16(r, 0) = B16(b, 0xE);
	B16(r, 2) = B16(b, 0xC);
	r[4] = 4;
	for (k = 0; k < 4; k++) {
		r[0xE + k] = b[0x12 + 4 * k];
		r[0x12 + k] = b[0x13 + 4 * k];
	}
	for (k = 0; k < 21; k++) {
		e = b + 4 * k;
		if ((e[0x23] & 0x7F) == 0x7F && e[0x21] == 0xFF && e[0x22] == 0xFF) {
			if (found)
				break;
			r[6] = k + 1;
		} else if (e[0x20] == k) {
			if (!found) {
				found = 1;
				r[6] = k;
			}
			r[7] = k;
			if (band == 0)
				bdt_rate_set(idx, 0, k, b[9], (u32 *)(e + 0x20));
			bdt_rate_set(idx, 1, k, b[9], (u32 *)(e + 0x20));
		}
	}
	bdt_range_set(idx, r, b[9]);
	return 1;
}

/* 0x15220: 2.4 GHz rate power record - band range 1..14, sub-band and chain
 * layout, per-rate entries (rate, 2 chain bytes, offset) with the rates in
 * between two entries linearly interpolated (unless flag 0x08: one word per
 * entry, no interpolation) */
u32 rec_rates2g(u32 x, u32 off)
{
	u32 w[0x58 / 4], rng[6], t, idx, nsb, i, k, set, y0, y1, x0, x1, r;
	s32 v, m;
	u8 *b = (u8 *)w, *g = (u8 *)rng, *tb = (u8 *)&t, *e;

	CLEAR(b, 0x58);
	CLEAR(g, 0x18);
	bd_read(x, w, off, 0x58);
	k = B16(b, 2);
	if (!bd_csum_ok(b, k < 0x58 ? k : 0x58))
		return 0;
	idx = bd_set_idx(0, 0);
	B16(g, 0) = ch_mhz(0, 1);
	B16(g, 2) = ch_mhz(0, 14);
	nsb = b[0xA] < 4 ? b[0xA] : 4;
	if (!(b[0xC] & 8)) {
		k = b[0xB] < 4 ? b[0xB] : 4;
		g[5] = k;
		os_memcpy(g + 8, b + 0x14, (k & 0xFF) < 6 ? (k & 0xFF) : 6);
		if (nsb < 2)
			return 0;
		g[7] = b[0x48];
		g[6] = b[0x44 + 4 * nsb];
		m = (s32)b[0xA] - 1;
		g[4] = m >= 3 ? 3 : m;
		for (k = 0; g[4] > k; k = (k + 1) & 0xFF) {
			g[0xE + k] = b[0x48 + 4 * k];
			if (k)
				g[0xE + k] -= 1;
			g[0x12 + k] = b[0x4C + 4 * k];
		}
	} else {
		g[5] = b[0xB];
		g[4] = b[0xA];
	}
	set = b[8] >> 4;
	bdt_range_set(idx, g, set);
	bdt_b1_set(0, b + 0xD);
	bdt_b0_set(0, b + 0xC);
	bdt_e_set(idx, 0, set, (u16 *)(b + 0x10));
	bdt_e_set(idx, 1, set, (u16 *)(b + 0x12));
	for (i = 0; g[4] > i; i = (i + 1) & 0xFF)
		for (k = 0; g[5] > k; k = (k + 1) & 0xFF) {
			const u16 *p = (const u16 *)(b + 8 * i + 2 * k + 0x18);

			bdt_h_set(idx, 0, i, k, set, p);
			bdt_h_set(idx, 1, i, k, set, p + 0xC);	/* +0x30 */
		}
	for (i = 0; i < nsb; i = (i + 1) & 0xFF) {
		e = b + 4 * i;
		t = *(u32 *)(e + 0x48);
		if (b[0xC] & 8) {
			tb[1] = e[0x4A];
			tb[2] = b[0xE];
			bdt_rate0_set(idx, 0, set, &t);
			tb[1] = e[0x49];
			tb[2] = b[0xE];
			bdt_rate0_set(idx, 1, set, &t);
		} else {
			tb[1] = e[0x4A] + b[0xE];
			tb[2] = e[0x4A] - b[0xE];
			bdt_rate_set(idx, 0, e[0x48], set, &t);
			tb[1] = e[0x49] + b[0xE];
			tb[2] = e[0x49] - b[0xE];
			bdt_rate_set(idx, 1, e[0x48], set, &t);
		}
	}
	for (i = 0; (s32)i < (s32)nsb - 1; i = (i + 1) & 0xFF) {
		e = b + 4 * i + 0x48;
		y1 = e[3] & 0x7F;
		x1 = e[0];
		x0 = e[4];
		y0 = e[7] & 0x7F;
		for (r = (x1 - 1) & 0xFF; r > x0; r = (r - 1) & 0xFF) {
			tb[0] = r;
			v = bd_interp(y0, y1, x0, x1, r);
			tb[3] = v & 0x7F;
			v = bd_interp(e[6], e[2], x0, x1, r);
			tb[1] = v + b[0xE];
			tb[2] = v - b[0xE];
			bdt_rate_set(idx, 0, r, set, &t);
			v = bd_interp(e[5], e[1], x0, x1, r);
			tb[1] = v + b[0xE];
			tb[2] = v - b[0xE];
			bdt_rate_set(idx, 1, r, set, &t);
		}
	}
	return 1;
}

/* 0x15536: 5 GHz rate power record (sub-band b[9]) - like rec_rates2g with one
 * power chain per entry, optional extra words (flag 0x20) */
u32 rec_rates5g(u32 x, u32 off)
{
	u32 w[0x48 / 4], rng[6], t, idx, nsb, i, k, set, y0, y1, x0, x1, r, c;
	s32 v, m;
	u8 *b = (u8 *)w, *g = (u8 *)rng, *tb = (u8 *)&t, *e;

	CLEAR(b, 0x48);
	CLEAR(g, 0x18);
	bd_read(x, w, off, 0x48);
	k = B16(b, 2);
	if (!bd_csum_ok(b, k < 0x48 ? k : 0x48))
		return 0;
	idx = bd_set_idx(1, b[9]);
	B16(g, 0) = B16(b, 0x16);
	B16(g, 2) = B16(b, 0x14);
	k = b[0xB] < 4 ? b[0xB] : 4;
	g[5] = k;
	os_memcpy(g + 8, b + 0x18, (k & 0xFF) < 6 ? (k & 0xFF) : 6);
	nsb = b[0xA] < 4 ? b[0xA] : 4;
	set = b[8] >> 4;
	bdt_range_set(idx, g, set);
	bdt_b1_set(1, b + 0xD);
	if (!(b[0xC] & 8)) {
		c = g[9];
		g[9] = g[8];
		g[8] = c;
		if (nsb < 2)
			return 1;
		g[7] = b[0x38];
		g[6] = b[0x34 + 4 * nsb];
		m = (s32)b[0xA] - 1;
		g[4] = m >= 3 ? 3 : m;
		for (k = 0; g[4] > k; k = (k + 1) & 0xFF) {
			g[0xE + k] = b[0x38 + 4 * k];
			if (k)
				g[0xE + k] -= 1;
			g[0x12 + k] = b[0x3C + 4 * k];
		}
	}
	bdt_range_set(idx, g, set);
	bdt_b1_set(1, b + 0xD);
	bdt_b0_set(1, b + 0xC);
	bdt_e_set(idx, 0, set, (u16 *)(b + 0x10));
	bdt_e_set(idx, 1, set, (u16 *)(b + 0x12));
	if (b[0xC] & 0x20) {
		bdt_e_set(idx, 2, set, (u16 *)(b + 0x34));
		bdt_e_set(idx, 3, set, (u16 *)(b + 0x36));
	}
	for (i = 0; g[4] > i; i = (i + 1) & 0xFF) {
		u16 h;

		e = b + 8 * i;
		h = B16(e, 0x1E);
		B16(e, 0x1E) = B16(e, 0x1C);
		B16(e, 0x1C) = h;
		for (k = 0; g[5] > k; k = (k + 1) & 0xFF)
			bdt_h_set(idx, 1, i, k, set, (u16 *)(e + 0x1C + 2 * k));
	}
	for (i = 0; i < nsb; i = (i + 1) & 0xFF) {
		e = b + 4 * i;
		t = *(u32 *)(e + 0x38);
		if (b[0xC] & 8) {
			tb[1] = e[0x39];
			tb[2] = b[0xE];
			bdt_rate0_set(idx, 1, set, &t);
		} else {
			tb[1] = e[0x39] + b[0xE];
			tb[2] = e[0x39] - b[0xE];
			bdt_rate_set(idx, 1, e[0x38], set, &t);
		}
	}
	for (i = 0; (s32)i < (s32)nsb - 1; i = (i + 1) & 0xFF) {
		e = b + 4 * i + 0x38;
		y1 = e[3] & 0x7F;
		y0 = e[7] & 0x7F;
		x1 = e[0];
		x0 = e[4];
		for (r = (x1 - 1) & 0xFF; r > x0; r = (r - 1) & 0xFF) {
			tb[0] = r;
			v = bd_interp(y0, y1, x0, x1, r);
			tb[3] = v & 0x7F;
			v = bd_interp(e[5], e[1], x0, x1, r);
			tb[1] = v + b[0xE];
			tb[2] = v - b[0xE];
			bdt_rate_set(idx, 1, r, set, &t);
		}
	}
	return 1;
}
