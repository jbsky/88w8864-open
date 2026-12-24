/* ps_queue.c - power-save queueing, DMA transfer, TX kick, open-source.
 *   ps_enqueue(sta, pkt, r2, ac, more)   stock 0x8212  queue pkt on station sta's
 *        power-save list of AC ac (node from the pool at 0x18D58; pool empty ->
 *        the frame is freed), count it (+16 / +72 with more), mark the AC
 *   dma_xfer(ch, a1, src, len, fl)       stock 0xEFD2  one host DMA transfer on
 *        channel ch (channel 2 with IRQs off), barrier, wait done, ack
 *   rx_desc_post(d)                      stock 0x123E4 post a 32-byte RX
 *        descriptor on DMA channel 3, count, re-arm / stop channel 2 by the
 *        thresholds at 0x18B08 / 0x18B0C
 *   txq_kick(ev)                         stock 0x13FD2 run the TX scheduler of
 *        every queue whose event bit is set (7, 0..4)
 */
#include "os.h"

u32 ps_enqueue(u32 sta, u32 pkt, u32 r2, u32 ac, u32 more)
{
	u32 n = buf_alloc(W(0x18D58)), S, sl, v;

	(void)r2;
	if (!n) {
		buf_free(pkt);
		return 1;
	}
	W(n + 4) = 0;
	W(n + 8) = 0;
	W(n + 12) = 0;
	W(n + 16) = 0;
	W(n) = pkt;
	irq_save();
	S = PEER_QUEUES + 92 * sta;
	sl = S + 4 * REG8(TID_TO_AC + ac);
	if (!W(sl + 24)) {
		W(sl + 24) = n;
	} else {
		W(W(sl + 44) + 4) = n;
		W(n + 8) = W(S + 4 * REG8(TID_TO_AC + ac) + 44);
		sl = S + 4 * REG8(TID_TO_AC + ac);
	}
	W(sl + 44) = n;
	if (more) {
		W(S + 72) += 1;
		v = 1;
	} else {
		W(S + 16) += 1;
		v = 0;
	}
	REG8(S + 76 + REG8(TID_TO_AC + ac)) = v;
	W(S + 68) += 1;
	irq_restore();
	*(volatile u16 *)(pkt + 92) = 2;
	return 0;
}

void dma_xfer(u32 ch, u32 a1, u32 src, u32 len, u32 fl)
{
	u32 a = 0x8000E000 + 4 * ch;

	if (ch == 2)
		irq_save();
	W(a + 0x810) = src;
	W(a + 0x820) = a1;
	W(a + 0x800) = len;
	os_dsb();
	W(a + 0x840) = 0x841300 | (fl << 24);
	while (!(W(a + 0x8A0) & 1))
		;
	W(a + 0x8A0) = 0;
	if (ch == 2)
		irq_restore();
}

void rx_desc_post(volatile u8 *d)
{
	u32 r = HOST_CMD, n;

	if (d) {
		d[31] = 0x80;
		dma_xfer(3, W(r + 4), (u32)d, 32, 2);
		W(r + 4) = *(volatile u32 *)(d + 8);
		n = W(r) + 1;
		W(r) = n;
		if (n == 1 && W(0x18B08) && W(0x18B0C) > 1) {
			W(0xC0003040) = 0;
			dma_ch_cfg(2, 0, W(0x18B08));
			return;
		}
		if (n < W(0x18B0C))
			return;
	}
	W(r) = 0;
	if (W(0x18B08))
		dma_ch_off(2);
	REG32(0x80000C2C) = 2;
}

u32 txq_kick(u32 ev)
{
	u32 r = 0;

	if (ev < 128)
		return 0;
	if (ev & 0x4000) {
		txq_sched(7);
		r = 1;
	}
	if (ev & 0x80) {
		txq_sched(0);
		r = 1;
	}
	if (ev & 0x100) {
		txq_sched(1);
		r = 1;
	}
	if (ev & 0x200) {
		txq_sched(2);
		r = 1;
	}
	if (ev & 0x400) {
		txq_sched(3);
		r = 1;
	}
	if (ev & 0x800) {
		txq_sched(4);
		r = 1;
	}
	return r;
}
