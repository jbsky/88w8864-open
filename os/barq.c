/* barq.c - Block-Ack retransmit queue completion, open-source.
 *   ba_rtx_done(q)   stock 0x14026  for the 64-bit BA bitmap at q + 1288
 *       (8 bytes), unlink and release every queued frame (list q + 1280 /
 *       1284, count q + 1312) whose sequence number is acknowledged; per-AC
 *       / per-station / retry histograms as the TX completion path.  The
 *       list cursor and its predecessor carry over from bit to bit, as stock.
 *   ba_rtx_run(n)    stock 0x14264  drain queue n (0x2E6B0 + 1336 n) under
 *       IRQs off, then raise the TX event (RTOS queue 3, bit 0x80 << n)
 */
#include "os.h"

void ba_rtx_done(u32 q)
{
	u32 base = H(q + 1320), j, k = 0, cur = W(q + 1280), prev = 0, r7 = 0;

	for (j = 0; j <= 7; j = (j + 1) & 0xFF) {
		u32 sl = B(q + j + 1288), bi;

		for (bi = 0; bi < 8; bi = (bi + 1) & 0xFF, k = (k + 1) & 0xFF, sl >>= 1) {
			u32 fp, d;

			if (!(sl & 1))
				continue;
			fp = (base + k) & 0xFFF;
			if (!cur)
				continue;
			d = ((fp - (H(W(W(cur) + 4) + 24) >> 4) + 4096) & 0xFFF) & 0xFFFF;
			if (d > 64)
				continue;
			do {
				u32 fr = W(cur), r8 = 0, tq;

				/* the frame is not in the queue any more (it was acknowledged
				 * before): the stock went on to the end of the queue, forgot
				 * the frames that follow and sent them again */
				d = ((H(W(fr + 4) + 24) >> 4) - fp) & 0xFFF;
				if (d && d < 2048)
					break;
				if (W(fr + 84) & 1) {
					prev = cur;
					cur = W(cur + 4);
					continue;
				}
				if ((H(W(fr + 4) + 24) >> 4) != fp) {
					prev = cur;
					cur = W(cur + 4);
					continue;
				}
				W(cur + 12) = 0;
				r8 = cur;
				if (W(q + 1280) == cur)
					W(q + 1280) = W(cur + 4);
				if (W(q + 1284) == cur)
					W(q + 1284) = prev;
				if (prev)
					W(prev + 4) = W(cur + 4);
				B(q + 1312) = B(q + 1312) - 1;
				tq = H(W(cur) + 88);
				if (tq - 8 < 4) {
					W(0x18B94) += 1;
				} else {
					u32 rt, a = 0, t;

					r7 = W(BA_STATIONS + 4 * tq);
					H(r7 + 170) = H(r7 + 170) + 1;
					tq = H(W(cur) + 88);
					if (tq < 8)
						W(MAC_CTX + 44 * B(0x18D32 + tq) + 356) += 1;
					fr = W(cur);
					rt = B(fr + 95);
					tq = H(fr + 88);
					if (tq < 8) {
						a = rt < 64 ? 0x1F848 + 256 * tq + 4 * rt - 4 : 0x1F848 + 256 * tq + 252;
						W(a) += 1;
						W(MAC_CTX + 4 * H(W(cur) + 88) + 396) += 1;
					}
					fr = W(cur);
					rt = B(fr + 95);
					W(fr + 108) = 0x80000001 | (((s32)(rt - 1) < 16 ? (rt - 1) & 0xFF : 15) << 8);
					t = B(W(cur) + 91);
					if ((t >> 4) == 10)
						W(MAC_CTX + 28 * (t & 15) + 324) += 1;
					W(W(cur) + 84) = 0;
					H(W(cur) + 88) = 9;
					B(W(cur) + 94) = 0;
					rx_stat_log((volatile u8 *)W(cur));
					buf_free(W(cur));
					if (W(0x18B18) && r7)
						W(r7 + 252) = 0;
					B(W(cur) + 95) = 0;
				}
				W(0x18C48) += 1;
				cur = W(cur + 4);
				W(r8) = 0;
				W(r8 + 4) = 0;
				break;
			} while (cur);
		}
	}
	B(q + 1310) = 0;
}

/* the Block-Ack of queue n is here: free what it acknowledges; 1: it is still awaited */
static u32 drain(u32 n)
{
	u32 q = BA_STREAMS + 1336 * n, busy = 0;

	irq_save();
	if (B(q + 1316)) {
		busy = 1;
	} else {
		ba_rtx_done(q);
		softba_refill(n);
		if (B(q + 1312))
			rom_q_91e(3, 0x80u << n, 0, 0);
		else
			B(q + 1318) = 1;
	}
	irq_restore();
	return busy;
}

static void leave(u32 n, u32 late)
{
	u32 q = BA_STREAMS + 1336 * n;

	if (late)
		rom_q_91e(3, 0x80u << n, 0, 0);
	else
		W(q + 1300) += 1;
	W(q + 1296) += 1;
}

/* the same for a session of softba.c, whose Block-Ack is awaited longer: the stock gave up after
 * some hundreds of microseconds, sent all again, and then the Block-Ack came.  1: come back. */
u32 ba_rtx_look(u32 n, u32 t0, u32 most)
{
	u32 late, busy;

	irq_save();
	busy = B(BA_STREAMS + 1336 * n + 1316);
	irq_restore();
	if (!busy) {
		/* before drain(): its event lets the transmit thread start the next group at once */
		softba_came(n, t0);
		drain(n);
		late = 0;
	} else if (REG32(CLOCK_US) - t0 < most) {
		return 1;
	} else {
		softba_late(n);
		/* sent again */
		B(BA_STREAMS + 1336 * n + 1316) = 0;
		late = 1;
	}
	leave(n, late);
	softba_next(n);
	return 0;
}

void ba_rtx_run(u32 n)
{
	u32 q = BA_STREAMS + 1336 * n, lim, i;

	if (softba_wait(n))
		return;
	lim = W(0x197CC + 4 * H(q + 1332)) + 4 * B(q + 1312);
	for (i = 0; i < lim; i++) {
		__asm__ volatile("movs r0, #0\n1: adds r0, r0, #1\n cmp r0, #20\n bcc 1b" ::: "r0", "cc");
		if (!drain(n))
			break;
	}
	leave(n, i == lim);
}
