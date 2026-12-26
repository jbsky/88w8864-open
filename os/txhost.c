/* txhost.c - host TX descriptor to frame, open-source.
 *   tx_from_host(hd, buf, paid, pq, pe)   stock 0x3C1C  turn a host TX descriptor
 *     hd and its frame buf into a firmware frame (header at buf - 116): queue,
 *     retry budget, multicast flag, probe responses rebuilt by the firmware
 *     (country element), the rate words (fixed rate tables at 0xC00B577C for
 *     legacy / HT fixed rates, else the station's rate block), beamforming /
 *     STBC / LDPC bits, station counters and the last-rate record; *paid, *pq,
 *     *pe = station id, queue, station.  Returns the frame (0: no station, freed).
 *   Transcribed label for label (5 arguments: one on the stack).
 */
#include "os.h"

static u32 fc_of(u32 fr)
{
	return H(W(fr + 4) + 2);
}

u32 tx_from_host(volatile u8 *hd, u32 buf, volatile u32 *paid, volatile u32 *pq, volatile u32 *pe)
{
	u32 fr = buf - 116, q, e = 0, aid = 0, h, k, sl, fp;

	if (B(WMM_ON))
		q = hd[1];
	else {
		q = 1;
		H(hd + 2) = 0;
	}
	sl = hd[31];
	fp = hd[30];
	rx_stat_pop(hd);
	ROM_MEMCLR(fr, 116);
	/* not in the stock: bit 0 of the flags of the descriptor, the host has
	 * encrypted the frame itself (a group frame of a VLAN interface, which
	 * has a key of its own) */
	if (hd[56] & 1)
		H(fr + 106) = FR_CRYPTED;
	B(fr + 105) = sl;
	B(fr + 104) = fp == 1 ? 0x55 : 0;
	W(fr + 4) = buf;
	B(fr) = W(RETRY_LIMIT) + 1;
	if (q <= 3 && ld32u(W(fr + 4) + 6) == 0xFFFF && H(W(fr + 4) + 10) == 0xFF) {
		H(fr + 32) = 0;
	} else {
		H(fr + 32) = H(hd + 2);
		if (q > 3)
			e = W(BA_STATIONS + 4 * q);
	}
	h = W(fr + 4);
	if ((q < 4 && ((H(h + 2) >> 2) & 3) != 2) || (B(h + 6) & 1)) {
		fr_rate_desc((volatile u32 *)fr);
		h = W(fr + 4);
		if (!(H(h + 2) & 12) && ((H(h + 2) >> 4) & 0xF) == 5) {
			u32 body = h + 32, n;

			sl = 0;
			if (B(RADIO_STATE + 65)) {
				k = mac_tbl_find((const volatile u8 *)(h + 18));
				ie_country_fix(k, (volatile u8 *)(u32)B(body + 12), H(W(fr + 4)) - 12);
			} else {
				if (W(RADIO_STATE + 44))
					sl = mac_tbl_find((const volatile u8 *)(h + 18));
				n = probe_build(W(RADIO_STATE + 44) ? sl : 0, (volatile u8 *)body);
				H(W(fr + 4)) = n;
			}
			B(fr) = 2;
			W(fr + 16) = (MAC(0x618) * sl) << 10;
			W(fr + 20) = 0;
			W(fr + 28) |= 0x2000000;
			H(fr + 2) |= 0x8000;
		}
		goto L3FAC;
	}
	if (q < 4 && (hd[29] & 8)) {
		W(fr + 44) = 0xC00B579C;
		goto L3FAC;
	}
	if (!W(FIXED_RATE_ON))
		goto L3F0E;
	W(fr + 44) = RATE_WORDS;
	for (k = 0; k < 4; k++)
		W(W(fr + 44) + 8 * k) |= 0x800000;
	{
		u32 m = W(hd + 20), j, v, idx;

		if (m == 1 || m == 2 || m == 8) {
			idx = 0;
			rt_code(hd[0], (u8 *)&idx);
			for (j = 0; j < 4; j++) {
				u32 x;

				v = W(RATE_WORDS + 8 * j);
				v = bf(v, idx & 0xFF, 8, 7) & ~0x33u;
				W(RATE_WORDS + 8 * j) = v;
				B(RATE_WORDS + 8 * j + 3) = rt_ant();
				x = idx & 0xFF;
				if (W(hd + 20) == 1) {
					if (x != 1)
						idx = x - 1;
				} else if (x != 4) {
					idx = x - 1;
				}
			}
			v = W(RATE_WORDS + 24) & ~0x7F00u;
			W(RATE_WORDS + 24) = v + (W(hd + 20) == 1 ? 0x100 : 0x500);
		} else if (m == 4) {
			u32 r8 = hd[0], bw, sgi;

			if (!e)
				e = sta_find_ctx((const volatile u8 *)(W(fr + 4) + 6));
			if (e) {
				bw = sta_ht_mode(B(e + 13)) & 0xFF;
				sgi = sta_ht40(B(e + 13)) & 0xFF;
			} else {
				bw = W(CUR_WIDTH) & 0xFF;
				sgi = W(RADIO_STATE + 56) == 2 ? 1 : 0;
			}
			for (j = 0; j < 4; j++) {
				v = W(RATE_WORDS + 8 * j);
				v = (v & ~3u) + 1;
				v = bf(v, sgi, 6, 1);
				v = bf(v, r8, 8, 7);
				v = bf(v, bw, 4, 2);
				W(RATE_WORDS + 8 * j) = v;
				B(RATE_WORDS + 8 * j + 3) = rt_ant();
				if (r8 && r8 != 32)
					r8 = (r8 - 1) & 0xFF;
			}
			W(RATE_WORDS + 24) &= ~0x7F00u;
		}
	}
	if (W(FIXED_RATE_LIST) && H(hd + 8) >= 4096)
		B(fr) = W(FIXED_RATE_TRIES) - ((W(RATE_WORDS + 28) >> 16) & 0xF) + 1;
	else
		B(fr) = W(FIXED_RATE_TRIES) + 1;
	W(fr + 28) &= ~0x1000u;
	MAC(0x194) |= 1;
	W(fr + 40) = W(W(fr + 44));
	if (q < 4)
		W(hd + 24) = W(RATE_WORDS);
	if (!(((fc_of(fr) >> 9) & 1) | W(0x18B24)))
		e = sta_find_ctx((const volatile u8 *)(W(fr + 4) + 12));
	goto L3FAC;
L3F0E:
	h = W(fr + 4);
	if (!(((H(h + 2) >> 9) & 1) | W(0x18B24)))
		e = sta_find_ctx((const volatile u8 *)(h + 12));
	else if (!e)
		e = sta_find_ctx((const volatile u8 *)(h + 6));
	if (!e) {
		B(fr + 94) = 0;
		H(fr + 88) = 10;
		W(RX_COUNTERS + 24) += 1;
		buf_free(fr);
		W(hd + 60) |= 1;
		return 0;
	}
	{
		u32 i = B(e + 13), r;

		if (B(STA_RATES + 4 * (u32)((s32)(s16)i * 149) + 578) || (H(fr + 32) & 0x80)) {
			/* ToDS alone (we are a client) picks the +96 entry; a
			 * 4-address frame (ToDS + FromDS, mesh) is not one: the
			 * stock test sent it to an empty entry, read as legacy,
			 * which cleared the block-ack policy (A-MPDU dropped) */
			if (ld32u(e + 42) || (fc_of(fr) & 0x300) == 0x100)
				r = sq_ent_60(i);
			else
				r = sq_ent_20(i);
		} else {
			r = sq_ent(i);
		}
		W(fr + 44) = r;
		W(fr + 40) = W(r);
		if (W(FIXED_RATE_LIST))
			W(fr + 28) &= ~0x1000u;
		else
			W(fr + 28) |= 0x1000;
	}
L3FAC:
	W(hd + 24) = W(fr + 40);
	if (!(W(fr + 40) & 3))
		H(fr + 32) &= ~0x60u;
	W(hd + 60) |= 1;
	if (!e)
		e = sta_find_ctx((const volatile u8 *)(W(fr + 4) + 6));
	if (e) {
		aid = H(e + 8);
		if (((B(e + 24) >> 2) & 3) == 1 && (W(fr + 40) & 3) == 1 && ((W(fr + 40) >> 8) & 0x7F) > 7)
			W(fr + 28) |= 32;
	} else {
		aid = 0;
		h = W(fr + 4);
		if (B(h + 6) & 1)
			e = sta_find_ctx((const volatile u8 *)(h + 12));
	}
	k = popcount(rt_ant()) & 0xFF;
	if (k == 2 || k == 3) {
		u32 v = W(fr + 40), j;

		if ((v & 3) == 1 && ((v >> 8) & 0x7F) > (k == 2 ? 7u : 15u)) {
			W(fr + 40) = v & ~0x800000u;
			for (j = 0; j < 8; j++)
				W(W(fr + 44) + 8 * j) &= ~0x800000u;
		}
	}
	if ((W(RADIO_STATE + 468) | W(0xC00031F8)) && (W(fr + 40) & 3) == 2 && ((W(fr + 40) >> 4) & 3) > 1) {
		u32 v = W(fr + 28) | 0x10020;

		W(fr + 28) = v;
		if (W(RADIO_STATE + 468) == 2)
			W(fr + 28) = v | 0x20000;
	}
	if (e) {
		H(e + 166) += 1;
		if (((fc_of(fr) >> 2) & 3) == 2) {
			u32 c = B(0x1C474), x = 0, ok = 0;

			B(e + 161) = (W(W(fr + 44)) >> 8) & 0x7F;
			B(e + 162) = (W(W(fr + 44)) >> 4) & 3;
			B(e + 163) = W(W(fr + 44)) & 3;
			if (c == 1) {
				ok = 1;
				x = 0x1C475;
			} else if (c == 3) {
				if (B(0x1C47C) == 1) {
					ok = 1;
					x = e + 164;
				} else if (B(0x1C47C) == 2 && B(e + 190) != 0xFF) {
					ok = 1;
					x = e + 190;
				}
			}
			if (ok) {
				u32 v;

				B(fr + 39) |= 16;
				v = B(fr + 39);
				B(fr + 39) = v | (B(x) << 2);
				W(fr + 28) |= 0xC000000;
			}
		}
	}
	k = B(e + 13);
	if (k < 64 && !B(0x20088 + k)) {
		u32 rw = W(fr + 44);

		B(0x18D3A) = W(rw) & 3;
		B(0x18D3C) = (W(rw) >> 4) & 3;
		B(0x18D3B) = (W(rw) >> 6) & 1;
		B(0x18D3D) = (W(rw) >> 8) & 0x7F;
	}
	{
		u32 rw = W(fr + 44), x;

		H(fr + 114) = bf(H(fr + 114), (W(rw) >> 4) & 3, 5, 2);
		H(fr + 114) = bf(H(fr + 114), 1u << (W(rw) & 3), 0, 3);
		x = bf(H(fr + 114), (W(rw) >> 6) & 1, 7, 1) & 0xFFFF;
		H(fr + 114) = x;
		if ((x & 7) == 4) {
			B(fr + 115) = (W(rw) >> 8) & 0xF;
			H(fr + 114) = bf(H(fr + 114), (((W(rw) >> 8) & 0x7F) >> 4) & 3, 3, 2);
		} else {
			B(fr + 115) = (W(rw) >> 8) & 0x7F;
		}
	}
	H(fr + 112) = H(W(fr + 4));
	if (hd[30])
		hd[30] -= 1;
	*pe = e;
	*paid = aid;
	*pq = q;
	return fr;
}
