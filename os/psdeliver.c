/* psdeliver.c - power-save state change / U-APSD delivery, open-source.
 *   ps_deliver(da, aid, ps, trig, tid, uapsd, acs, e)   stock 0x58B4
 *     Station aid changes power-save state (ps) or sends a U-APSD trigger:
 *     - U-APSD (BSS flag 0x18B64, delivery-enabled ACs in acs): deliver the
 *       buffered frames of the trigger-enabled ACs 4..0 (EOSP on the last when
 *       leaving the service period), or a QoS null with EOSP if none;
 *     - otherwise (legacy power save) flush the first AC list to the hardware,
 *       BA frames back to their BA queue, the rest on queue 3;
 *     then the station's PS state, and the TIM bit when nothing is left.
 *   Transcribed branch for branch (eight arguments: four on the stack).
 *   ps_rx_update(f, tid, sta)   stock 0x5BC2  PM bit of a received frame
 */
#include "os.h"

/* trigger-enabled test of AC j in the low nibble of acs (stock bit order) */
static u32 ac_on(u32 j, u32 acs)
{
	switch (j) {
	case 4: return (acs << 28) != 0;
	case 3: return acs & 1;
	case 2: return (acs >> 1) & 1;
	case 1: return (acs >> 3) & 1;
	default: return (acs >> 2) & 1;
	}
}

u32 ps_deliver(u32 da, u32 aid, u32 ps, u32 trig, u32 tid, u32 uapsd, u32 acs, volatile u8 *e)
{
	u32 S, sent = 0, j, p, n;

	if (B(TID_TO_AC + tid) == 4)
		trig = 0;
	S = PEER_QUEUES + 92 * aid;
	if (ps != 1 && !trig)
		goto state;
	if (!B(WMM_ON) || !uapsd)
		goto legacy;
	acs &= 0xFF;
	if (!(acs & 15))
		goto legacy;
	irq_save();
	for (j = 5; j-- > 0; ) {
		u32 sl;

		if (trig && !ac_on(j, acs))
			continue;
		sl = S + 4 * j;
		while ((n = W(sl + 24))) {
			p = W(n);
			if (W(S + 72) > 1) {
				H(W(p + 4) + 2) |= 0x2000;
				H(p + 32) &= ~16u;
			} else {
				H(W(p + 4) + 2) &= ~0x2000u;
				if (ps != 1)
					H(p + 32) |= 16;
				else
					H(p + 32) &= ~16u;
			}
			sent = (sent + 1) & 0xFF;
			H(p + 32) &= ~0x60u;
			if (W(BA_CTRL + 72))
				W(p + 28) |= 0x2000;
			H(p + 88) = 3;
			if (!tx_submit_key((volatile u8 *)p, 3, e)) {
				B(p + 94) = 0;
				H(p + 88) = 10;
				buf_free(p);
			}
			peer_q_unlink(aid, n, j);
			buf_free(n);
		}
	}
	if (!sent && trig)
		null_send((const volatile u16 *)da, (const volatile u16 *)S, aid, tid, 1, 1, e);
	irq_restore();
	goto state;
legacy:
	irq_save();
	while ((n = W(S + 4 * B(TID_TO_AC) + 24))) {
		u32 fc, q;

		p = W(n);
		if (W(S + 16) > 1)
			H(W(p + 4) + 2) |= 0x2000;
		else
			H(W(p + 4) + 2) &= ~0x2000u;
		fc = H(W(p + 4) + 2);
		q = H(p + 88);
		if (((fc >> 2) & 3) == 2 && ((fc >> 4) & 0xF) == 8 && ((H(p + 32) >> 5) & 3) == 3 && q > 3) {
			u32 c32 = H(p + 32);

			W(p + 28) &= ~0x300u;
			H(p + 32) = c32 & ~0x60u;
			B(p) = 1;
			W(0xC0004F2C + 4 * q) += 1;
			if (!W(BA_CTRL + 20 * q + 12))
				goto drop;
			W(p + 28) &= ~0x2000u;
			if (!tx_submit_key((volatile u8 *)p, q, e))
				goto drop;
		} else {
			H(p + 32) &= ~0x60u;
			W(p + 28) |= 0x2000;
			H(p + 88) = 3;
			if (!tx_submit_key((volatile u8 *)p, 3, e))
				goto drop;
		}
		goto unlink;
drop:
		B(p + 94) = 0;
		H(p + 88) = 10;
		buf_free(p);
unlink:
		peer_q_unlink(aid, n, B(TID_TO_AC));
		buf_free(n);
	}
	irq_restore();
state:
	H(S + 6) = ps & 0xFFFF;
	if ((ps & 0xFFFF) == 1)
		W(S + 84) = 0;
	if (!W(S + 16) || !W(S + 72))
		tim_update_if(H(S + 90), H(S + 20), 0);
	return 0;
}

/* stock 0x5BC2 (with the nofwps patch of the base image at 0x5BD8: a station
 * already in state 1 is left to the host): power-management bit of a received
 * frame f of station sta - wake-up delivers and decrements the BSS doze count,
 * a trigger in U-APSD (PM set) delivers the trigger-enabled ACs */
u32 ps_rx_update(volatile u8 *f, u32 tid, volatile u8 *sta)
{
	u32 t8 = tid & 0xFF, fl, ac, all, k, c;

	if (!sta || sta[7] == 1)
		return (u32)f;
	if (!((*(volatile u16 *)(f + 2) >> 12) & 1)) {
		sta[7] = 1;
		ps_deliver((u32)(f + 6), *(volatile u16 *)(sta + 8), 1, 0, t8, sta[141],
			   *(volatile u32 *)(sta + 140), sta);
		k = sta[143];
		c = REG8(BSS_STA_COUNT + k);
		if (c)
			REG8(BSS_STA_COUNT + k) = c - 1;
		return t8;	/* the call's stack arguments overwrote the saved r0 */
	}
	if (!REG8(WMM_ON))
		return (u32)f;
	fl = sta[140];
	all = (fl & 15) == 15;
	if (!all) {
		ac = REG8(TID_TO_AC + tid);
		if (ac == 3) {
			if (!(fl & 1))
				return (u32)f;
		} else if (ac == 2) {
			if (!(fl & 2))
				return (u32)f;
		} else if (ac == 1) {
			if (!(fl & 8))
				return (u32)f;
		} else if (ac == 0) {
			if (!(fl & 4))
				return (u32)f;
		} else {
			return (u32)f;
		}
	}
	*(volatile u32 *)(PEER_QUEUES + 92 * *(volatile u16 *)(sta + 8) + 84) = all ? 0 : 1;
	ps_deliver((u32)(f + 6), *(volatile u16 *)(sta + 8), 2, 1, t8, sta[141],
		   *(volatile u32 *)(sta + 140), sta);
	return t8;	/* the stock pops its saved r0, overwritten by the call's stack arguments */
}
