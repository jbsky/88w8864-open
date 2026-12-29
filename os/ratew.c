/* ratew.c - TX rate word builder, open-source.
 *   sta_ldpc(i, kind)              stock 0x81AC  LDPC bit: the BSS setting when
 *                                  station i's HT / VHT capability matches it
 *   rate_word(w, kind, idx, bw, sta) stock 0x9FE6 build the 32-bit rate word *w
 *       for a legacy / HT / VHT rate: format, bandwidth, short GI, preamble,
 *       LDPC, STBC (two or more chains), class, index, then the capability byte
 *       w[3] (rt_cap_ok).  Returns that byte.  Store for store as the stock.
 */
#include "os.h"

u32 sta_ldpc(u32 i, u32 kind)
{
	u32 c = W(RADIO_STATE + 60), x = 0, s = STA_TABLE + 276 * i;

	if (kind == 2)
		x = (REG8(s + 58) >> 4) & 1;
	else if (kind == 1)
		x = REG8(s + 40) & 1;
	return c == x ? c & 0xFF : 0;
}

u32 rate_word(volatile u32 *w, u32 kind, u32 idx, u32 bw, u32 sta)
{
	u32 stbc = 0, s = STA_TABLE + 276 * sta, v, r;

	if (W(RADIO_STATE + 48) == 1 && popcount(rt_ant()) > 1)
		stbc = 1;
	v = bf(*w, kind, 0, 2);
	*w = v;
	if (!kind) {
		v &= ~0x70u;
		*w = v;
		*w = bf(*w, sta_flag5(sta), 15, 1);
		*w = bf(*w, rt_leg_cls(idx), 16, 6);
	} else if (kind == 2) {
		v = bw == 4 ? (v & ~0x30u) + 32 : bf(v, bw, 4, 2);
		*w = v;
		*w = bf(*w, sta_ht_cap(sta, bw), 6, 1);
		if (W(RADIO_STATE + 56) == 3)
			*w = *w & ~0x40u;
		*w = bf(*w, W(RADIO_STATE + 52), 15, 1);
		*w = bf(*w, sta_ldpc(sta, kind), 22, 1);
		v = bf(*w, rt_vht_cls(idx & 15, bw, (idx >> 4) & 3), 16, 6);
		*w = v;
		if (!((((v >> 8) & 0x7F) >> 4) & 3) && (REG8(s + 59) & 7))
			*w = bf(v, stbc, 2, 1);
	} else {
		v &= ~0x30u;
		if (bw)
			v += 16;
		*w = v;
		*w = bf(*w, rt_ht_cls(idx, (v >> 4) & 3), 16, 6);
		*w = bf(*w, sta_ht_cap(sta, bw), 6, 1);
		if (W(RADIO_STATE + 56) == 3)
			*w = *w & ~0x40u;
		v = bf(*w, W(RADIO_STATE + 52), 15, 1);
		*w = v;
		if (((v >> 8) & 0x7F) < 8 && (REG8(s + 41) & 3))
			*w = bf(v, stbc, 2, 1);
	}
	*w = bf(*w, idx, 8, 7);
	*w = bf(*w, sta_ldpc(sta, kind), 22, 1);
	r = rt_cap_ok(kind, idx);
	((volatile u8 *)w)[3] = r;
	return r;
}

#define TL      0x18EA8u        /* legacy airtime ticks, 14 x u32 */
#define TH      0x18EE0u        /* HT ticks, 24 x 2 u32 */

static u32 word_ticks(u32 w)
{
	u32 fmt = w & 3, i = (w >> 8) & 0x7F;

	if (fmt == 1)
		return W(TH + 8 * i + 4 * ((w >> 4) & 3));
	if (fmt == 2)
		return rt_rate_kbps(i & 15, (i >> 4) & 3, (w >> 4) & 3, (w >> 6) & 1);
	return W(TL + 4 * i);
}

/* stock 0xA45A: add rate (kind, idx, bw) to the 8-byte-entry rate set rs
 * (count byte at +88, entries from +104), kept sorted by airtime (insertion
 * from the top); 0xFF if the set is full (57).  Returns the new entry's slot. */
u32 rate_set_add(volatile u8 *rs, u32 kind, u32 idx, u32 bw)
{
	u32 t, n, p;

	if (kind == 0 && idx < 14)
		t = W(TL + 4 * idx);
	else if (kind == 2)
		t = rt_rate_kbps(idx & 15, (idx >> 4) & 3, bw, 0);
	else
		t = W(TH + 8 * idx + 4 * bw);
	n = rs[88];
	if (n == 57)
		return 0xFF;
	n = n == 255 ? 0 : (n + 1) & 0xFF;
	rate_word((volatile u32 *)(rs + 8 * n + 104), kind, idx, bw, *(volatile u32 *)rs & 0xFF);
	for (p = n; p; ) {
		u32 e = (u32)rs + 8 * p, a, b, c, d;

		if (word_ticks(W(e + 96)) <= t)
			break;
		a = W(e + 96);
		b = W(e + 100);
		c = W(e + 104);
		p = (p - 1) & 0xFF;
		W(e + 96) = c;
		d = W(e + 108);
		W(e + 100) = d;
		W(e + 104) = a;
		W(e + 108) = b;
	}
	*(volatile u32 *)(rs + 88) = n;
	return p;
}

/* stock 0xA536: build station rs[0]'s rate set for band class b (1..3): the
 * legacy / HT / VHT rates both sides support above the airtime threshold of the
 * current basic rate, sorted, then the five per-AC management rate slots
 * (+572..576), the first HT (+580) / VHT (+584) entries and the lowest HT MCS
 * (+579).  Returns 1, 0 if b is out of range.  Transcribed label for label;
 * the VHT-skip path reuses the last slot index as the stock does (r4, 0 on
 * the first pass where the stock has the caller's r4). */
/* not in the stock, which takes it for granted: whether station sid (entry S) takes
 * the short guard interval in the VHT frames of width bw (0: 20, 1: 40, 2: 80 MHz) */
#define VHT_SGI(S, sid, bw)	((bw) == 2 ? REG8((S) + 58) & 0x20 : sta_ht_cap(sid, bw))

u32 rate_set_build(volatile u8 *rs, u32 b)
{
	u16 vm[4];
	u32 cnt4, sid, ht, sl, w34, S, cap, vmap, fp = 0, m24, m20, msk[2], thr, r4 = 0;
	u32 first_vht = 0, first_ht = 0, sel = 0xFF, i, j, n;

	vm[0] = H(0x18690);
	vm[1] = H(0x18692);
	vm[2] = H(0x18694);
	vm[3] = H(0x18696);
	cnt4 = bss_cnt4();
	if (cnt4 > 1 || b > 3 || !b)
		return 0;
	{
		u32 p = AIRTIME + 172 + 16 * b + 8 * cnt4 - 16;

		m24 = W(p);
		m20 = W(p + 4);
	}
	sid = *(volatile u32 *)rs & 0xFF;
	ht = sta_ht_mode(sid) & 0xFF;
	sl = sta_w30(sid) & 0xFFFF;
	w34 = sta_w34(sid);
	S = STA_TABLE + 276 * sid;
	cap = ld32u(S + 58);
	vmap = 0xFFFF;
	if (cap) {
		vmap = ld32u(S + 54);
		if (((vmap >> 4) & 3) != 3)
			fp = 2;
		else if (((vmap >> 2) & 3) != 3)
			fp = 1;
		if (b == 2) {
			if (fp == 2)
				fp = 1;
		} else if (b == 1 && fp > 1) {
			fp = 0;
		}
	}
	for (i = 0; i < 3; i++, vmap >>= 2) {
		u32 c = vmap & 3;

		vm[i] = c == 0 ? 0xFF : c == 1 ? 0x1FF : c == 2 ? 0x3FF : 0;
	}
	if (W(CUR_BAND) == 1 && (ht == 1 || ht == 4)) {
		if (b == 2) {
			m24 = 0x206;
			m20 = 0xFE00;
		} else if (b == 3) {
			m24 = 0x206;
			m20 = 0xE0FE00;
		}
	}
#define HT_MCS3_7	0x00F8u	/* HT MCS bitmap bits: single-stream 3..7 */
#define HT_MCS9_11	0x0E00u	/* two-stream 9..11 */
	/* ra1: a peer at 20 MHz gets the single-stream MCS 3..7 (26..65 Mbit/s)
	 * instead of the 2-stream MCS 9..11 of the stock masks: same PHY rates
	 * with one stream, two more steps below MCS 12, usable when the peer's
	 * second chain is weak.  b is the router's chain count (sta_rate_init:
	 * popcount of rt_ant), 3 on the wrt1900ac (rt_ant 0x0F). */
	if (b >= 2 && !ht) {
		m24 = (m24 | HT_MCS3_7) & ~HT_MCS9_11;
		m20 &= ~HT_MCS9_11;
	}
#define HT_MCS1_2	0x0006u	/* single-stream 1..2 */
#define HT_MCS1_7	0x00FEu	/* single-stream 1..7 */
	/* ra5: the same at 40 MHz (ht 1): m24 holds the 20 MHz entries, m20 the
	 * 40 MHz ones.  20 MHz keeps MCS 1..2 only; 40 MHz gets the
	 * single-stream MCS 1..7 (27..135 Mbit/s) instead of the 2-stream
	 * 9..11 (same PHY rates), then 12..15.  The stock masks left the rate
	 * control on 20 MHz MCS 9 toward a peer with a weak second chain. */
	if (b >= 2 && ht == 1) {
		m24 &= HT_MCS1_2;
		m20 = (m20 | HT_MCS1_7) & ~HT_MCS9_11;
	}
	if (!(w34 >> 8)) {
		m24 = 30;
		m20 = 252;
	}
	if (W(CUR_BAND) == 1)
		sl &= ~15u;
	if (w34)
		sl = W(CUR_BAND) == 1 ? sl & 0xE0 : sl & 3;
	msk[0] = w34 & m24;
	msk[1] = 0;
	if (!ht)
		msk[0] |= w34 & m20;
	else
		msk[1] = w34 & m20;
	if (!REG8(0x18D61))
		thr = W(AIRTIME + 328 + 4 * REG8(AIRTIME));
	else
		thr = W(TH + 8 * REG8(AIRTIME) + 4 * ht);
	if (cap) {
		u32 x;

		if (!fp || b == 1) {
			msk[0] = 14;
			x = 28;
		} else if (fp == 1 || b == 2) {
			msk[0] = 0x101;
			x = 0x406;
		} else {
			msk[0] = 3;
			x = 0x304;
		}
		/* not in the stock: only those that the host has left to the
		 * station ("iw set bitrates"), and the legacy rates below the
		 * VHT ones when that is none */
		msk[0] &= w34;
		x &= w34;
		if (msk[0] | x)
		sl = 0;
		msk[1] = x;
	}
	ROM_MEMCLR((u32)rs + 104, 464);
	W((u32)rs + 88) = 0xFF;
	for (i = 0; i < 14; i++) {
		if (W(TL + 4 * i) < thr)
			continue;
		if ((i == 5 || i == 6) && (sl & 8))
			i = 7;
		if ((1u << i) & sl)
			rate_set_add(rs, 0, i, 0);
	}
	for (i = 0; i < 24; i++) {
		u32 lim = ht <= 1 ? ht : 1;

		for (j = 0; j <= lim; j++) {
			if (W(TH + 8 * i + 4 * j) < thr || !(msk[j] & (1u << i)))
				continue;
			r4 = rate_set_add(rs, 1, i, j) & 0xFF;
			if (r4 == 0xFF)
				break;
			if (!first_ht) {
				W((u32)rs + 580) = r4;
				first_ht = 1;
			}
			if (rs[579] == 0xFF && W(TH + 8 * i + 4 * j))
				rs[579] = r4;
		}
	}
	if ((ht == 1 || ht == 4) && !ld32u(S + 58)) {
		s32 k;

		for (k = 23; k >= 0; k--)
			if (msk[0] & (1u << k)) {
				r4 = rate_set_add(rs, 1, k & 0xFF, 0) & 0xFF;
				sel = r4 == 0xFF ? W((u32)rs + 88) & 0xFF : r4;
				break;
			}
	}
	for (i = 0; i < 10; i++) {
		for (j = 0; j < 3; j++) {
			u32 bw = ht == 4 ? 2 : ht, x, y;

			x = W(0x18E3C + 24 * j + 12 * cnt4 + 4 * bw) & vm[j];
			y = W(0x18E84 + 12 * j + 4 * fp) & (1u << i);
			if (!(x & y))
				continue;
			if (!(bw == 2 && i == 9 && W(RADIO_STATE + 56) != 2 && VHT_SGI(S, sid, bw))) {
				r4 = rate_set_add(rs, 2, (i | j << 4) & 0xFF, bw) & 0xFF;
				if (r4 == 0xFF)
					break;
			}
			if (!first_vht) {
				W((u32)rs + 584) = r4;
				first_vht = 1;
			}
			if (W(RADIO_STATE + 56) == 3 && VHT_SGI(S, sid, bw) &&
			    (i > 4 || (j == 2 && bw == 2) || (j == 1 && bw == 2 && i == 4))) {
				r4 = rate_set_add(rs, 2, (i | j << 4) & 0xFF, bw) & 0xFF;
				if (r4 == 0xFF)
					break;
				W((u32)rs + 8 * r4 + 104) |= 0x40;
			}
		}
	}
	n = W((u32)rs + 88) & 0xFF;
	if (W(RADIO_STATE + 56) == 3 && n != 0xFF) {
		u32 w = W((u32)rs + 8 * ((n + 1) & 0xFF) + 96);

		if ((w & 3) == 1) {
			u32 bw = (w >> 4) & 3, k = (w >> 8) & 0x7F;

			if (sta_ht_cap(sid, bw)) {
				r4 = rate_set_add(rs, 1, k, bw) & 0xFF;
				W((u32)rs + 8 * r4 + 104) |= 0x40;
			}
		}
	}
	n = W((u32)rs + 88) & 0xFF;
	for (i = 0; i < 5; i++) {
		u32 t = 0x18FA0 + 4 * i, v;
		s32 k;

		v = w34 ? REG8(t + 3) : (sl >> 5) ? REG8(t + 2) : REG8(t + 1);
		if (v == 0xFF) {
			if (sel != 0xFF)
				rs[572 + i] = sel;
			continue;
		}
		for (k = (s32)n; k >= 0; k--)
			if (((W((u32)rs + 104 + 8 * k) >> 8) & 0x7F) == v) {
				rs[572 + i] = k;
				break;
			}
	}
	if (rs[572] == 0xFF)
		rs[572] = 0;
	return 1;
}
