/* rxframe.c - one received frame, open-source.
 *   rx_frame(i)   stock 0x5E1E  frame at the read index of RX ring i (36-byte
 *     ring descriptors at 0xC00A92F8): length checks; control frames handled
 *     here (PS-Poll -> ps_poll, BlockAckReq -> BAR match + RX thread event,
 *     RTS / CF-End PM bit); action frames update the PM state; data / mgmt go to
 *     the host: next host RX descriptor, software decryption (rx_decrypt) with
 *     the IV / MIC adjustment, rate / bandwidth / GI of the RX descriptor, the
 *     per-chain RSSI (signed 12-bit, /16, per-band offset table 0x1C5BC), noise,
 *     DMA of the frame and descriptor post; then re-arm the ring slot and the
 *     beacon-sync flag.  Returns 1.  Transcribed label for label.
 */
#include "os.h"


u32 rx_frame(u32 i)
{
	u32 q = RX_RINGS + 36 * i, idx, d, h, len, fc, r4 = 0, r9 = 0, r8 = 0, r7, mode, k;

	idx = (W(q + 28) >> 3) & 0x1FF;
	W(q + 24) = idx;
	d = W(W(q + 20) + 8 * idx + 4);
	h = d + 96;
	len = H(h);
	if (len <= 96)
		goto out;
	len -= 96;
	if (len > 4096) {
		W(RX_DROPS + 16) += 1;
		goto out;
	}
	fc = H(h + 2);
	softba_pm(h);
	if (!(fc & 12) && ((fc >> 4) & 0xF) == 13) {
		r4 = sta_find_ctx((const volatile u8 *)(h + 12));
		if (r4)
			ps_rx_update((volatile u8 *)h, 8, (volatile u8 *)r4);
	}
	fc = H(h + 2);
	if (((fc >> 2) & 3) == 1) {
		switch ((fc >> 4) & 0xF) {
		case 10:
			/* feature ps1: mac80211 owns client power save (beacons, TIM,
			 * buffering), so the PS-Poll goes to the host like a data frame */
			goto host;
		case 9:
			softba_ba(0, 0);
			if (!B(0x18AFF))
				break;
			ba_bar_match((volatile u8 *)h);
			if (MAC(0x10) != MAC(0x14))
				rom_q_91e(3, 16, 0, 0);
			break;
		case 5:
			W(RX_DROPS + 48) += 1;
			break;
		case 11:
			if (B(RADIO_STATE + 66))
				break;
			if (!r4 && !(r4 = sta_find_ctx((const volatile u8 *)(h + 12))))
				break;
			ps_rx_update((volatile u8 *)h, 0, (volatile u8 *)r4);
			break;
		}
		goto out;
	}
	if (!(fc & 12) && ((fc >> 4) & 0xF) == 14) {
		if (sta_find_ctx((const volatile u8 *)(h + 12)))
			W(RX_DROPS + 44) += 1;
		goto out;
	}
host:
	H(h) = len;
	r4 = rx_desc_peek();
	if (!r4)
		goto out;
	B(r4 + 26) = 0;
	r7 = len;
	if (!B(RADIO_STATE + 67) && (H(h + 2) & 0x4000)) {
		u32 dst = W(r4 + 4), c, fp = 0, p = dst;

		c = sta_find_ctx((const volatile u8 *)(h + ((B(h + 6) & 1) ? 18 : 12)));
		if (c) {
			k = B(c + 142);
			if (k == 0) {
				if (H(RADIO_STATE + 28))
					r9 = 4, r8 = 4;
				dst += 32;
				fp = 1;
				p = dst;
			} else if (k != 1 && H(RADIO_STATE + 28)) {
				r9 = 8;
				r8 = B(c + 50) == 2 ? 8 : 12;
			}
		}
		p = fp ? p : (u32)h;
		{
			u32 n0 = H(h);
			u32 pnf = rx_pn_out(h);	/* before: the decryption may be in place */

			if (rx_decrypt((volatile u8 *)h, p, (volatile u8 *)c, 0))
				goto out;
			if (H(h) < n0)
				B(r4 + 26) = 1 | pnf;
		}
		if (fp) {
			r7 = 32;
		} else {
			r7 = (H(h) + 32) & 0xFFFF;
			H(h) = r7;
		}
	}
	fc = H(h + 2);
	if (!(fc & 12) && ((fc >> 4) & 0xF) == 13 && B(h + 32) == 3 && !B(h + 33))
		ba_tbl_clear();
	mode = ((W(d + 84) & 0xFFFFFF) >> 3) & 7;
	H(r4 + 2) = (H(r4 + 2) & ~7u) | mode;
	mode = ((W(d + 84) & 0xFFFFFF) >> 3) & 7;
	if (mode == 0 || mode == 1) {
		B(r4 + 3) = (W(d + 24) >> 24) & 0xF;
	} else if (mode == 2) {
		if ((W(d + 20) & 0x3F) < 24) {
			u32 x = bf(H(r4 + 2), (W(d + 20) >> 7) & 1, 5, 2);

			H(r4 + 2) = x;
			H(r4 + 2) = bf(x & 0xFFFF, (W(d + 24) >> 7) & 1, 7, 1);
			B(r4 + 3) = W(d + 20) & 0x3F;
		}
	} else if (mode == 4) {
		if (((W(d + 24) >> 4) & 0xF) < 10) {
			u32 x = bf(H(r4 + 2), (W(d + 20) >> 10) & 3, 3, 2);

			H(r4 + 2) = x;
			x = bf(x & 0xFFFF, W(d + 20) & 3, 5, 2);
			H(r4 + 2) = x;
			H(r4 + 2) = bf(x & 0xFFFF, W(d + 24) & 1, 7, 1);
			B(r4 + 3) = (W(d + 24) >> 4) & 0xF;
		}
	}
	{
		u32 adj = r9 + r8, n, v;
		s16 s[4];

		B(r4 + 28) = B(d + 11);
		n = H(h) + adj;
		H(h) = n;
		H(r4) = n;
		B(r4 + 29) = 1;
		v = W(d + 44);
		s[0] = (v >> 12) & 0xFFF;
		s[1] = v & 0xFFF;
		v = W(d + 48);
		s[2] = (v >> 12) & 0xFFF;
		s[3] = v & 0xFFF;
		for (k = 0; k < 4; k++) {
			u32 m = W(d + 84) & 0xFFFFFF, t = RSSI_OFFSETS + 4 * k;
			s32 off = (signed char)B(t + 2), x = s[k];

			if (m & 16)
				off = (signed char)B(t + 3);
			else if (m & 8)
				off = (signed char)B(t + 1);
			x = x >= 2048 ? -((4096 - x) >> 4) : x >> 4;
			s[k] = x;
			s[k] = (u16)s[k] + off;
		}
		B(r4 + 30) = W(CUR_CHANNEL);
		B(r4 + 24) = B(d + 7);
		B(r4 + 16) = s[0];
		B(r4 + 17) = s[1];
		B(r4 + 18) = s[2];
		B(r4 + 19) = s[3];
		B(r4 + 20) = B(d + 6);
		B(r4 + 21) = B(d + 5);
		B(r4 + 22) = B(d + 4);
		B(r4 + 23) = W(d + 20) >> 24;
		dma_xfer(3, W(r4 + 4), h, r7, 2);
		rx_desc_post((volatile u8 *)r4);
	}
out:
	ring_fill((void *)q);
	if (W(PREAMBLE_AUTO))
		B(PREAMBLE_SHORT) = (W(SOFTAP_MODE) || (W(d + 84) & 1)) ? 1 : 0;
	return 1;
}
