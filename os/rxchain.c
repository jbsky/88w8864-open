/* rxchain.c - host RX DMA chain build, open-source.
 *   rx_chain_build()   stock 0x31D6  (queue mode > 4: defer to the hardware queue)
 *     map the current receive window of the 1320-byte chain block at 0xC00051E0
 *     (split at the ring end) by DMA, then for up to 16 received descriptors:
 *     allocate a host buffer by length (no buffer: run TX completion and stop),
 *     build the chained transfer descriptors, link them; then age the
 *     duplicate-detection flags of entries with the same source / TID by their
 *     big-endian sequence key.  Returns the bytes queued.
 */
#include "os.h"

static u32 bswap(u32 x)
{
	return (x << 24) + ((x & 0xFF00) << 8) + ((x & 0xFF0000) >> 8) + (x >> 24);
}

u32 rx_chain_build(void)
{
	u32 e, a, b, d, i, s, buf, d2, n, tot = 0;
	s32 o, j;

	if (W(TX_QUEUE_PICKED) > 4 && !W(0xC0003120) && hwq_full(W(TX_QUEUE_PICKED) - 5)) {
		ac_mark((W(TX_QUEUE_PICKED) - 5) & 0xFF);
		return 0;
	}
	e = DMA_CHAINS + 1320 * W(DMA_CHAIN_HALF);
	W(e + 16) = e + 296;
	a = W(HOST_RINGS + 4 * W(TX_QUEUE_PICKED) - 4);
	W(e + 12) = a;
	b = W(0xC0005C80 + 4 * W(TX_QUEUE_PICKED) - 4);
	d = b - a;
	if (d >= 1024) {
		W(e + 20) = 0;
		W(e + 8) = 0x10400;
	} else {
		W(e + 8) = d | 0x10000;
		W(e + 20) = e + 24;
		W(e + 24) = (1024 - d) | 0x10000;
		W(e + 28) = W(0xC0005C30 + 4 * W(TX_QUEUE_PICKED) - 4);
		W(e + 32) = W(e + 16) + d;
		W(e + 36) = 0;
	}
	dma_start(0, e + 8);
	irq_save();
	i = 0;
	W(e + 4) = 0;
	for (;;) {
		u32 f = 0;

		s = e + 64 * i + 296;
		if ((s32)W(s + 60) >= 0)
			break;
		if (B(s + 1) == 8) {
			f = 1;
			B(s + 1) = 1;
		}
		if (W(TX_QUEUE_PICKED) == 20)
			f++;
		buf = buf_alloc_len(f, B(s + 1) & 0x7F, B(s + 29), H(s + 8) + 116);
		if (!buf) {
			tx_done();
			break;
		}
		W(s + 60) &= ~0x80000000u;
		W(HOST_RINGS + 4 * W(TX_QUEUE_PICKED) - 4) = W(s + 16);
		d2 = e + 16 * W(e + 4) + 40;
		n = H(s + 8);
		if (n < 32) {
			W(DATA_PATH + 116) += 1;
			n = 32;
		}
		W(d2) = n;
		W(d2) = n | 0x10000;
		W(d2 + 8) = buf + 116;
		W(d2 + 12) = 0;
		W(d2 + 4) = W(s + 4);
		tot += H(s + 8);
		if (W(e + 4))
			W(e + 16 * W(e + 4) + 36) = d2;
		i = W(e + 4) + 1;
		W(e + 4) = i;
		if (i >= 16)
			goto age;
	}
	if (!W(e + 4))
		goto out;
age:
	W(e) = W(HOST_RINGS + 4 * W(TX_QUEUE_PICKED) - 4);
	n = W(e + 4);
	for (o = (s32)n - 1; o >= 0; o--) {
		u32 s2 = e + 64 * o + 296, key, src, tid;

		if (!(B(s2 + 1) & 0x80))
			continue;
		key = bswap(W(s2 + 32));
		src = W(s2 + 36);
		tid = B(s2 + 1) & 0x7F;
		for (j = (s32)n - 1; j >= 0; j--) {
			u32 t = e + 64 * j + 296, c = B(t + 1), v;

			if (!(c & 0x80))
				continue;
			c &= 0x7F;
			B(t + 1) = c;
			if (W(t + 36) != src || c != tid)
				continue;
			v = bswap(W(t + 32));
			if (v < key)
				B(t + 1) = c | 0x80;
		}
		break;
	}
out:
	irq_restore();
	return tot;
}
