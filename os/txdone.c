/* txdone.c - TX completion handling, open-source.
 *   tx_done()   stock 0x2CB2  walk the host TX-done ring (MAC 0x9B0 base, 0x9B4
 *     end, 0x9B8 read, 0x9BC write).  For each completed frame: find its station
 *     (BA queues: the queue's peer, else by address), feed the BA receive-side
 *     window, account the retry count against the retry limit (per-AC, per
 *     station, per-TID histograms), success / failure (frame control bit 0 of
 *     the descriptor = no ACK), the per-station consecutive-failure counter
 *     (station kick-out event at 0x18B18), and release the buffer or keep it
 *     for the BA retransmit path.  Per-pass MAC counters accumulate at
 *     0x1EC2C.  This is where the firmware consumes the TX status (the open
 *     version is where it can be reported to the host).  Transcribed branch
 *     for branch from the stock control flow.
 */
#include "os.h"

#define ROM_YIELD       ((u32 (*)(u32))0xFFFF6FA1)

static u32 is_qos_data(u32 p)
{
	u32 fc = H(W(p + 4) + 2);

	return ((fc >> 2) & 3) == 2 && ((fc >> 4) & 0xF) == 8;
}

static u32 is_data(u32 p)
{
	return ((H(W(p + 4) + 2) >> 2) & 3) == 2;
}

static void tid_cnt(u32 p, u32 off)
{
	u32 t = B(p + 91);

	if ((t >> 4) == 10)
		W(MAC_CTX + 28 * (t & 15) + off) += 1;
}

u32 tx_done(void)
{
	u32 lo = MAC(0x9B0), hi = MAC(0x9B4), cur = MAC(0x9B8);
	u32 end = MAC(0x9BC);

	while (end != cur) {
		u32 v = W(cur), p, f84, q, r6 = 0, h, lim, tr, d, x;

		if (!v)
			goto adv;
		p = (v & 0x10FFFFFC) | 0xC0000000;
		f84 = W(p + 84);
		q = H(p + 88);
		if (f84 & 8)
			goto status;
		if (q <= 3 && !(W(BA_CTRL + 20 * q + 12) && (f84 & 4)))
			goto by_addr;
		r6 = W(BA_STATIONS + 4 * q);
		if (!r6)
			goto by_addr;
		if (q > 3) {
			h = W(p + 4);
			if (!(((H(h + 2) >> 9) & 1) | W(0x18B24)))
				r6 = sta_find_ctx((const volatile u8 *)(h + 12));
		}
		goto ba;
by_addr:
		h = W(p + 4);
		r6 = sta_find_ctx((const volatile u8 *)(h + ((((H(h + 2) >> 9) & 1) | W(0x18B24)) ? 6 : 12)));
		if (r6 && !(H(W(p + 4) + 2) & 0x8000))
			ba_rx_frame(p, B(r6 + 13));
ba:
		{
			u32 tid = H(p + 32) & 0xF, e, c;

			if (q >= 4 || !is_qos_data(p))
				goto status;
			H(r6 + 2 * tid + 196) = H(W(p + 4) + 24) >> 4;
			e = r6 + tid;
			c = B(e + 228);
			if (!c)
				goto status;
			if (((H(r6 + 2 * tid + 196) + 1) & 0xFFF) == H(r6 + 2 * tid + 212)) {
				mac_254_clr(c >> 4);
				B(e + 228) = 0;
			}
		}
status:
		if (H(p + 2) & 1)
			goto failed;
		tr = B(p);
		lim = W(RETRY_LIMIT);
		if (tr >= lim) {
			W(p + 108) = 0;
			if (q >= 8)
				goto tidstat;
			W(0x1F848 + 256 * q) += 1;
			W(MAC_CTX + 4 * q + 396) += 1;
			if (q >= 4)
				goto tidstat;
			goto ac;
		}
		if (q >= 4 || B(p + 95))
			goto tidstat;
		if (tr == lim - 1) {
			W(MAC_COUNTERS) += 1;
			if (H(p + 88) < 8)
				W(MAC_CTX + 64 + 4 * H(p + 88)) += 1;
			if (is_data(p))
				tid_cnt(p, 328);
		} else {
			W(MAC_COUNTERS + 4) += 1;
			if (H(p + 88) < 8)
				W(MAC_CTX + 96 + 4 * H(p + 88)) += 1;
			if (is_data(p))
				tid_cnt(p, 332);
		}
		d = lim - B(p);
		if (d < 64)
			W(p + 108) = d;
		else if (lim)
			W(p + 108) = 63;
		W(MAC_CTX + 4 * q + 396) += 1;
		d = lim - B(p);
		if (d < 64)
			W(0x1F848 + 256 * q + 4 * d) += 1;
		else if (lim)
			W(0x1F848 + 256 * q + 252) += 1;
ac:
		if (!B(p + 95) && H(p + 88) < 8)
			W(MAC_CTX + 32 + 4 * H(p + 88)) += 1;
tidstat:
		/* feature txs1: unambiguous status for the host report (rx_stat_log):
		 * bit 31 valid, bit 0 acknowledged, bits 8-15 retries */
		lim = W(RETRY_LIMIT);
		d = B(p) >= lim ? 0 : lim - B(p);
		/* feature txs2: a frame of a block-ack queue (4..7) has B(p) forced
		 * to 1 when it is queued (txprep.c, txsched.c), so limit - B(p) is
		 * not a retry count.  Its retries are the software resubmissions
		 * counted in B(p + 95) minus the first one (as ba_rtx_done()), none
		 * for a frame that never went through txsched.c */
		if (q >= 4 && q < 8)
			d = B(p + 95) ? B(p + 95) - 1 : 0;
		W(p + 108) = 0x80000001 | ((d > 255 ? 255 : d) << 8);
		if (is_data(p) && !B(p + 95))
			tid_cnt(p, 324);
		W(MAC_COUNTERS + 76) += 1;
		x = W(0x18B18);
		if (x && r6 && ((W(p + 28) >> 8) & 3) != 1) {
			W(r6 + 252) = 0;
			if (q > 3 && B(DATA_PATH + 142 + q)) {
				W(MAC_REGS + 4 * q + 688) = W(0xC0005CF0 + 4 * q);
				B(DATA_PATH + 142 + q) = 0;
			}
		}
		if (((W(p + 28) >> 8) & 3) == 1)
			W(MAC_COUNTERS + 84) += 1;
		if (r6) {
			u32 n = (H(r6 + 172) + 1) & 0xFFFF;

			H(r6 + 172) = n;
			W(0x18738) = n;
		}
		goto done;
failed:
		W(p + 108) = 0x80000000 | ((W(RETRY_LIMIT) & 0xFF) << 8);	/* not acknowledged */
		W(MAC_COUNTERS + 8) += 1;
		if (q < 4) {
			if (H(p + 88) < 8)
				W(MAC_CTX + 128 + 4 * H(p + 88)) += 1;
		} else if (q - 4 < 2) {
			W(MAC_CTX + 28 * q + 164) += 1;
		}
		if (!is_data(p))
			goto done;
		tid_cnt(p, 336);
		x = W(0x18B18);
		if (x && r6) {
			u32 c = W(r6 + 252);

			W(r6 + 252) = c + 1;
			if (c > x) {
				W(r6 + 252) = 0;
				os_memcpy((void *)(DATA_PATH + 128), (const void *)r6, 6);
				if (B(r6 + 256))
					goto done;
				B(r6 + 256) = 1;
				hif_c2c_set(0x20000);
			}
		}
		if (!W(r6 + 252) || q <= 3 || B(DATA_PATH + 142 + q))
			goto done;
		{
			u32 a = MAC_REGS + 4 * q;

			W(0xC0005CF0 + 4 * q) = W(a + 688);
			W(a + 688) = 0x100;
			B(DATA_PATH + 142 + q) = 1;
		}
done:
		W(MAC_COUNTERS + 64) += 1;
		if (q <= 7) {
			if (q <= 3)
				goto ac_q;
		} else if (q != 12) {
			mbox_wait(0x44);
			W(DATA_PATH + 48) += 1;
			W(MAC_COUNTERS + 88) += 1;
			goto adv;
		}
		H(p + 88) = 8;
		B(p + 94) = 0;
		W(p + 84) = 0;
		if (B(p + 104) == 0x55 && q > 3 && q < 8) {
			u32 w = W(0xC0006338 + 4 * q);

			if (w) {
				W(0xC0006338 + 4 * q) = 0;
			}
		}
		rx_stat_log((volatile u8 *)p);
		buf_free(p);
		goto adv;
ac_q:
		softba_back(q, H(p + 2));
		if (!(f84 & 4)) {
			B(p + 94) = 0;
			H(p + 88) = 13;
			rx_stat_log((volatile u8 *)p);
			buf_free(p);
			W(p + 84) = 0;
			goto adv;
		}
		if (B(p + 90)) {
			u32 qq = q, r;

			while ((r = rtos_ev_set(0, (u32)&qq)))
				ROM_YIELD(r);
			rom_q_91e(0, 0x100, 0, 0);
		} else if (!(f84 & 12)) {
			B(p + 94) = 0;
			mbox_wait(19);
			H(p + 88) = 10;
			rx_stat_log((volatile u8 *)p);
			buf_free(p);
		}
		W(p + 84) &= ~1u;
adv:
		cur += 4;
		if (cur > hi)
			cur = lo;
		W(MAC_CTX + 256) += MAC(0xA5C);
		W(MAC_CTX + 256 + 28) += MAC(0xB5C);
		W(MAC_CTX + 256 + 4) += MAC(0xA6C);
		W(MAC_CTX + 256 + 32) += MAC(0xB6C);
	}
	MAC(0x9B8) = cur;
	return 0x8000A9B8;	/* what the stock leaves in r0 */
}
