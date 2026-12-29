/* txprep.c - host TX frame preparation and dispatch, open-source.
 *   tx_prepare(fr, e, q, aid)   stock 0x3486  build the descriptor flag word of a
 *     frame from the host (protection, QoS / ack policy, A-MSDU, short preamble,
 *     RTS), assign the QoS sequence number, choose the queue: multicast with
 *     buffered stations -> the BSS multicast queues (12 or per-BSS), power-save
 *     stations -> their PS lists (U-APSD delivery-enabled ACs), BA sessions ->
 *     the BA queue (session start bookkeeping), else straight to the hardware
 *     (tx_submit_key).  Returns 1 if the frame was taken, 0 if dropped / freed.
 *   Transcribed label for label from the stock control flow.
 */
#include "os.h"

#define CNT(o)  (W(RX_COUNTERS + (o)) += 1)

u32 tx_prepare(volatile u8 *fr, volatile u8 *e, u32 q, u32 aid)
{
	u32 h = W(fr + 4), fl = W(fr + 28), fc = H(h + 2), mc = B(h + 6) & 1;
	u32 fds = (fc >> 9) & 1, st = (fc >> 4) & 0xF, type, sl, rw, r7, r9 = 0, w, fmt, c32, k, r;

	sl = H(h) + 28;
	type = (fc >> 2) & 3;
	H(fr + 34) = sl & 0xFFFF;
	if (((fc >> 8) & 1) && fds) {
		H(fr + 34) = (sl & 0xFFFF) + 6;
		fl |= 1;
		sl += 6;
	}
	rw = (fl & 0x1000) ? (u32)fr + 40 : W(fr + 44);
	r7 = fl | 0x2000;
	if (mc)
		r7 |= 0x100;
	if (!W(0x187B4))
		r7 |= 0xC000000;
	CNT(88);
	if (type != 2)
		goto L365C;
	CNT(92);
	W(0x18B44) += 1;
	if (st == 8) {
		if (e && ld32u((u32)e + 18) == 0xFF)
			r7 |= 4;
		H(fr + 34) = H(fr + 34) + 2;
		sl += 2;
		c32 = H(fr + 32);
		r7 |= ((c32 >> 5) & 3) << 8;
		if (e) {
			r9 = W(e + 140);
			H(W(fr + 4) + 24) = ba_seq_get((u32)e, c32 & 0xF) << 4;
			ba_seq_inc((u32)e, H(fr + 32) & 0xF);
			if (B(0x1C46D)) {
				if (B(0x1C46B))
					r7 |= 0x20000000;
				if (B(0x1C471))
					r7 |= 4;
			}
		}
	}
	w = W(rw);
	fmt = w & 3;
	if (fmt == 1)
		r7 |= 0x40000;
	if (mc)
		goto L3628;
	if (!(H(fr + 32) & 0x80) && sl > W(RTS_THRESHOLD))
		r7 |= 32;
	if (W(ERP_PROTECTION)) {
		if (!(w & 3) && ((w >> 8) & 0x7F) > 3)
			r7 |= 0x80;
		else if (fmt == 1)
			r7 |= 0x80;
	} else if (fmt == 1) {
		u32 m = rt_mode();

		if (m == 2) {
			if (((W(rw) >> 4) & 3) == 1)
				r7 |= 0x80;
		} else if (m == 3) {
			r7 |= 0x80;
		}
	}
	w = W(rw);
	if ((w & 3) == 2 && W(DATA_PATH + 64))
		r7 |= 32;
	if ((w & 3) && W(RTS_ON) && W(0x18D54))
		r7 |= 32;
L3628:
	if (((H(W(fr + 4) + 2) >> 2) & 3) == 2) {
		k = B(0x20088 + e[13]);
		W(MAC_CTX + 28 * k + 320) += 1;
		fr[91] = B(0x20088 + e[13]) | 0xA0;
	}
	goto L3672;
L365C:
	if (type == 0) {
		q = 1;
		CNT(96);
		if (e)
			r9 = W(e + 140);
	}
L3672:
	q = softba_queue(q);
	c32 = H(fr + 32);
	if (((c32 >> 5) & 3) == 3) {
		if (!W(BA_CTRL + 20 * q + 12) || B(0x18B48 + q)) {
			CNT(76);
			goto fail;
		}
	} else if (q > 3) {
		CNT(8);
		goto fail;
	} else if (W(BA_CTRL + 20 * q + 12) && B(0x18AFE)) {
		q = 3;
	}
	H(fr + 88) = q;
	if (mc && fds && W(SOFTAP_MODE)) {
		W(fr + 28) = r7;
		k = mac_tbl_find((const volatile u8 *)(W(fr + 4) + 12)) & 0xFF;
		if (B(BSS_STA_COUNT + k)) {
			q = 12;
			if (!W(RADIO_STATE + 44) || W(0xC0003120)) {
				r = sq_peek(12);
				if (r)
					H(W(r + 4) + 2) |= 0x2000;
				H(fr + 88) = 12;
				if (tx_submit_key(fr, 12, e) == 1)
					return 1;
				CNT(12);
				goto fail;
			}
			r = hwq_peek(k);
			if (r)
				H(W(r + 4) + 2) |= 0x2000;
			H(fr + 88) = 12;
			if (hwq_push((u32)fr, k) == 1)
				return 1;
			CNT(16);
			goto fail;
		}
		if (B(0x18AFE)) {
			q = 3;
			H(fr + 88) = 3;
		}
		if (tx_submit_key(fr, q, e) == 1)
			return 1;
		CNT(20);
		goto fail;
	}
	if (B(RADIO_STATE + 66) || !aid)
		goto L38AC;
	{
		u32 S = PEER_QUEUES + 92 * aid, more = 0, t, a, v;

		if (H(S + 6) != 2)
			goto L3872;
		if (type != 2 && (type != 0 || st != 13))
			goto L3872;
		W(fr + 28) = r7;
		if (st != 8 && type != 0) {
			ps_enqueue(aid, (u32)fr, 0, 0, 0);
			goto tim;
		}
		if (st == 8) {
			t = c32 & 0xF;
		} else {
			H(fr + 32) = (c32 & ~15u) + 8;
			t = 8;
			more = 1;
		}
		a = B(TID_TO_AC + t);
		if ((a == 0 && (r9 & 8)) || (a == 1 && (r9 & 4)) || (a == 2 && (r9 & 2)) ||
		    (a == 3 && (r9 & 1))) {
			if (!W(S + 84))
				more = 1;
			ps_enqueue(aid, (u32)fr, 0, H(fr + 32) & 0xF, 1);
			if (!more)
				return 1;	/* stock: beq into the beq at 0x371C, Z from 'more == 0' */
			goto tim;
		}
		v = r9 & 0xFF;
		if (a != 3 && !(r9 & 1) && !(v & 2) && !(v & 8) && !(v & 4)) {
			ps_enqueue(aid, (u32)fr, 0, 0, 0);
			goto tim;
		}
		if (a == 3 && !(v & 2) && !(v & 8) && !(v & 4)) {
			ps_enqueue(aid, (u32)fr, 0, 0, 0);
			goto tim;
		}
		ps_enqueue(aid, (u32)fr, 0, H(fr + 32) & 0xF, 0);
tim:
		tim_update_if(H(S + 90), H(S + 20), 1);
		return 1;
	}
L3872:
	if (B(0x18AFC)) {
		if (!B(NO_ACK))
			goto L38AC;
		if (type == 2 && q > 2) {
			H(fr + 32) = (c32 & ~0x60u) + 32;
			q = 7;
			r7 |= 0x100;
		}
	} else if (!B(NO_ACK)) {
		goto L38AC;
	}
	r7 |= 0x100;
	H(fr + 32) = (H(fr + 32) & ~0x60u) + 32;
L38AC:
	if (!W(BA_CTRL + 20 * q + 12))
		goto L3A3C;
	/* the other frames of this queue keep their attempts: the stock left them only one */
	if (q <= 3 && !(type == 2 && st == 8 &&
	    sta_slot_match((const volatile u8 *)(W(fr + 4) + 6), H(fr + 32) & 0xF, q & 0xFF,
			   (const volatile u8 *)(W(fr + 4) + 12))))
		goto L3A3C;
	r7 &= ~0x2000u;
	W(0xC0004F2C + 4 * q) += 1;
	W(0xC0004F4C + 4 * q) += 1;
	H(fr + 32) &= ~0x60u;
	fr[0] = 1;
	if (q <= 3)
		goto L39E8;
	if (type != 2 || st != 8 ||
	    os_memcmp((const volatile u8 *)(0xC0005CF4 + 7 * q), (const volatile u8 *)(W(fr + 4) + 6), 6)) {
		fr[94] = 0;
		H(fr + 88) = 8;
		CNT(48);
		buf_free((u32)fr);
		return 0;
	}
	if (B(0x18BEA + q) == 1) {
		u32 tid = H(fr + 32) & 0xF, seq = H(W(fr + 4) + 24) >> 4, p;

		ba_win(q, seq);
		B(0x18BEA + q) = 0;
		p = (u32)e + 2 * tid;
		if (softba_first(q))
			H(p + 196) = (seq - 1) & 0xFFF;
		if (((H(p + 196) + 1) & 0xFFF) < seq) {
			H(p + 212) = seq;
			mac_254_set_wait(q);
			e[tid + 228] = 1 + 16 * q;
		}
	}
	W(fr + 28) = r7 & ~0x300u;
	if (tx_submit_key(fr, q, e) == 1)
		return 1;
	CNT(68);
	goto fail;
L39E8:
	if (type == 2 && st == 8 &&
	    sta_slot_match((const volatile u8 *)(W(fr + 4) + 6), H(fr + 32) & 0xF, q & 0xFF,
			   (const volatile u8 *)(W(fr + 4) + 12))) {
		W(fr + 28) = r7 & ~0x300u;
		if (softba_enqueue(fr, q) == 1)
			return 1;
		CNT(72);
		goto fail;
	}
	if (((H(fr + 32) >> 5) & 3) == 3) {
		CNT(80);
		goto fail;
	}
	r7 |= 0x2000;
L3A3C:
	H(fr + 88) = q;
	if (B(0x18AFE)) {
		q = 3;
		H(fr + 88) = 3;
	}
	W(fr + 28) = r7;
	if (tx_submit_key(fr, q, e) == 1)
		return 1;
fail:
	fr[94] = 0;
	H(fr + 88) = 11;
	CNT(52);
	buf_free((u32)fr);
	return 0;
}
