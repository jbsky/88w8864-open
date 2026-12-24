/* pspoll.c - PS-Poll handling, open-source.
 *   ps_poll(f)   stock 0x5CD0  a PS-Poll from station f + 12: if all four ACs
 *       are delivery-enabled (U-APSD), answer with a QoS null; otherwise send
 *       the first buffered frame of the highest non-delivery-enabled AC (3..0)
 *       with More Data from the queue depth, or a null frame if none; then the
 *       TIM bit.  This is the firmware's PS-Poll consumption point (the open
 *       version is where it can be handed to the host instead).
 */
#include "os.h"

/* delivery-enabled bit of AC j in the station's U-APSD flags (stock order) */
static u32 de_bit(u32 j)
{
	static const u8 b[4] = { 4, 8, 2, 1 };

	return b[j];
}

u32 ps_poll(volatile u8 *f)
{
	u32 ctx = sta_find_ctx(f + 12), aid, fl, S, sent = 0, j;

	if (!ctx)
		return 1;
	aid = H(ctx + 8);
	fl = W(ctx + 140) & 0xFF;
	irq_save();
	S = PEER_QUEUES + 92 * aid;
	if ((fl & 15) == 15) {
		sent = 1;
		null_send((const volatile u16 *)(f + 6), (const volatile u16 *)S, aid, 0, 1, 0,
			  (volatile u8 *)ctx);
		goto tim;
	}
	for (j = 4; j--; ) {
		u32 s, p;

		if (fl & de_bit(j))
			continue;
		s = W(S + 24 + 4 * j);
		if (!s)
			continue;
		p = W(s);
		if (W(S + 16) > 1)
			H(W(p + 4) + 2) |= 0x2000;
		else
			H(W(p + 4) + 2) &= ~0x2000u;
		sent = 1;
		if (W(BA_CTRL + 72))
			W(p + 28) |= 0x2000;
		H(p + 88) = 3;
		if (!tx_submit_key((volatile u8 *)p, 3, (volatile u8 *)ctx)) {
			REG8(p + 94) = 0;
			H(p + 88) = 10;
			buf_free(p);
		}
		peer_q_unlink(aid, s, j);
		buf_free(s);
		goto tim;
	}
	null_send((const volatile u16 *)(f + 6), (const volatile u16 *)S, aid, 0, 0, 0,
		  (volatile u8 *)ctx);
tim:
	S = PEER_QUEUES + 92 * aid;
	if (!W(S + 16) || !sent)
		tim_update_if(H(S + 90), H(S + 20), 0);
	irq_restore();
	return 0;
}
