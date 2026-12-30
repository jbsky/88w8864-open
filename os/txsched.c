/* txsched.c - TX queue scheduler (one pass over a queue), open-source.
 *   txq_sched(q)   stock 0x13A54  walk software queue q (list at +0x500): drop
 *     frames that are not for the queue's peer / in a done state / migrated to
 *     another queue / too old (0x7A120 ticks, per-retry histograms); refill the
 *     rate words of BA frames; count the A-MPDU length (BA window end, rate
 *     limit table 0x197B4 / 0x1979C, or softba_room(), sequence span >= 64) and mark the last
 *     frame of the burst; submit each frame to the hardware (tx_submit_key).
 *     Counters at 0x1E9F0 and per-AC in the MAC context.  Transcribed branch for
 *     branch from the stock control flow.  r8 (the peer of the hardware queue)
 *     starts at 0: the stock reads a stale caller register there, only on
 *     queues with a hardware index >= 8.
 */
#include "os.h"

#define CNT(o)  (W(MAC_COUNTERS + (o)) += 1)
#define AC(q)   (MAC_CTX + 44 * B(0x18D32 + (q)))
#define MAC600  REG32(CLOCK_US)

static u32 seq_of(u32 slot)
{
	return H(W(W(slot) + 4) + 24) >> 4;
}



u32 txq_sched(u32 q)
{
	u32 t = BA_STREAMS + 1336 * q, s, p, ba = BA_CTRL + 20 * q;
	u32 cnt = 0, last = 0, short_ = 0, seq0, seq1 = 0, r8 = 0, hq, st, x, r;
	u32 safe = 0;

	if (softba_closing(q))
		return 0;
	softba_refill(q);
	if (softba_turn(q))
		return 0;
	irq_save();
	if (!B(t + 0x525) || !(s = W(t + 0x500))) {
		irq_restore();
		return 0;
	}
	softba_hold(q);
	seq0 = seq_of(s);
top:
	p = W(s);
	if (W(p + 84) & 1)
		goto next;
	if (softba_asleep(q, B(p + 95)))
		goto next;
	if (softba_ahead(q, B(p + 95), seq_of(s) - seq0))
		goto end;
	if (B(t + 0x52A) != 1) {
		txq_remove(p, B(t + 0x523), 1);
		CNT(48);
		if (q < 8)
			W(AC(q) + 0x16C) += 1;
		goto next;
	}
	if (!os_memcmp((const volatile u8 *)(W(p + 4) + 6), (const volatile u8 *)(t + 0x518), 6))
		goto ours;
	st = H(p + 88);
	if (st >= 8) {
		CNT(100);
		if (q < 8)
			W(AC(q) + 0x17C) += 1;
		txq_remove(p, B(t + 0x523), 0);
		goto next;
	}
	if (B(t + 0x523) == st) {
		txq_remove(p, B(t + 0x523), 1);
		CNT(52);
		if (q < 8)
			W(AC(q) + 0x178) += 1;
		goto next;
	}
	irq_save();
	x = BA_STREAMS + 1336 * st;
	if (B(x + 0x525) && (x = W(x + 0x500))) {
		for (; x; x = W(x + 4))
			if (W(x) == p) {
				irq_restore();
				txq_remove(p, B(t + 0x523), 0);
				CNT(12);
				goto next;
			}
	}
	irq_restore();
	txq_remove(p, B(t + 0x523), 1);
	CNT(52);
	if (q < 8)
		W(AC(q) + 0x174) += 1;
	goto next;
ours:
	hq = B(t + 0x523);
	if (hq < 8)
		r8 = W(BA_STATIONS + 4 * hq);
	if (B(p + 95)) {
		if (MAC600 - W(p + 100) > 0x7A120 || softba_passed(q, seq_of(s))) {
			softba_old(q);
			if (q < 8) {
				u32 k = B(0x18D32 + q);

				W(0x1F748 + 256 * k + 4 * ((B(p + 95) - 1) & 63) + 4) += 1;
			}
			txq_remove(p, B(t + 0x523), 1);
			CNT(52);
			if (q < 8)
				W(0x1F748 + 256 * B(0x18D32 + q)) += 1;
			s = W(s + 4);
			x = W(0x18B18);
			if (x && r8) {
				u32 c = W(r8 + 252);

				W(r8 + 252) = c + 1;
				if (c > x) {
					W(r8 + 252) = 0;
					os_memcpy((void *)0x18BE4, (const void *)r8, 6);
					hif_c2c_set(0x20000);
				}
			}
			goto loop;
		}
		if (q < 8)
			W(AC(q) + 0x168) += 1;
	}
	else
		softba_begin(q, p);
	B(p) = softba_tries(q);
	B(p + 1) = 0;
	W(p + 84) = 5;
	B(p + 94) = 0;
	W(p + 28) &= ~0x2400u;
	W(p + 96) = MAC600;
	x = W(s + 4);
	if (x)
		seq1 = seq_of(x);
	if (!x || ((seq1 - seq0) & 0xFFF) >= 64 || softba_ahead(q, B(W(x) + 95), seq1 - seq0) || B(t + 0x52C) == cnt) {
		W(ba + 8) = 1;
		last = 1;
		B(t + 0x52B) = 1;
	}
	{
		u32 h = W(p + 4), fc = H(h + 2);

		if (((fc >> 2) & 3) != 2 || ((fc >> 4) & 0xF) != 8 || (B(h + 6) & 1)) {
			txq_remove(p, B(t + 0x523), 1);
			s = W(s + 4);
			CNT(44);
			if (q < 8)
				W(AC(q) + 0x180) += 1;
			goto loop;
		}
	}
	if (!(W(p + 40) & 3)) {
		r = W(p + 44);
		if (r == 0xC00B579C || r == 0xC00B57A4) {
			B(EVENT_STATE) = q;
			hif_c2c_set(0x4000);
			W(0x201C8 + 8) += 1;
			goto end;
		}
		W(p + 40) = (W(p + 40) & ~3u) + 1;
		x = W(r) & ~0x7F00u;
		W(r) = x;
		W(W(p + 44)) = (x & ~3u) + 1;
	}
	if (!W(FIXED_RATE_ON) && B(p + 95)) {
		if (r8) {
			if (ld32u(r8 + 42) || (H(W(p + 4) + 2) & 0x100))
				x = sq_ent_60(B(r8 + 13));
			else
				x = sq_ent_20(B(r8 + 13));
			W(p + 44) = x;
			W(p + 40) = W(x);
		} else {
			W(p + 40) = W(p + 40) & ~0x7F00u;
		}
	}
	cnt += 1;
	softba_sent(q, cnt - 1, seq_of(s));
	if (cnt == 1) {			/* bit 5: the chip sends an RTS; the threshold of the host sets it too */
		if (softba_rts(q, W(s + 4)))
			W(p + 28) |= 32;
		safe = W(p + 28) & 32;
	}
	x = softba_room(q, W(p + 40), safe);
	if (softba_answer(q) || softba_probe(q))
		x = 1;
	if (cnt >= x) {
		W(ba + 8) = 1;
		last = 1;
		B(t + 0x52B) = 1;
	}
	hq = B(t + 0x523);
	if (H(p + 34) < 1000)
		short_ = 1;
	if (last) {
		u32 a = 0x8000AEC0 + 4 * hq;

		B(p + 90) = 1;
		H(t + 0x534) = (W(p + 40) >> 8) & 0x7F;
		W(a) = (W(a) & 0xFFFF) | softba_tail(hq, short_ ? 0x4000000 : 0x3000000);
	} else {
		W(ba + 8) = 0;
		B(p + 90) = 0;
	}
	r = tx_submit_key((volatile u8 *)p, hq, (volatile u8 *)W(BA_STATIONS + 4 * B(t + 0x523)));
	if (r != 1) {
		txq_remove(p, B(t + 0x523), 1);
		CNT(36);
		if (q < 8)
			W(AC(q) + 0x184) += 1;
	}
	if (r == 1 && softba_again(B(p + 95)))
		H(p + 106) = FR_CRYPTED;
	cnt &= 0xFF;
	B(p + 95) += 1;
	W(0x18C44) += 1;
	if (last)
		goto end;
next:
	s = W(s + 4);
loop:
	if (s)
		goto top;
end:
	if (cnt) {
		B(t + 0x524) = 1;
		B(t + 0x526) = 0;
	} else {
		if (softba_asleep(q, 1))
			B(t + 0x524) = 0;
		B(t + 0x526) = 1;
	}
	irq_restore();
	softba_go(q);
	if (!cnt)
		softba_next(q);
	return 1;
}
