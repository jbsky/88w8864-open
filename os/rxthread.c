/* rxthread.c - RX thread, open-source.
 *   rx_mgmt_frame()  stock 0x61D4  one frame of host RX ring 3 (0xC00A9340):
 *       length check, host descriptor fields (rate / bandwidth / GI / NSS from
 *       the RX info words, per-chain RSSI corrected by the board offsets at
 *       0x1C5BC, noise, channel), DMA of the body to the host, post, refill.
 *       Returns 1, or 0 when the frame was dropped.
 *   rx_thread()      stock 0x6AC8  thread loop: wait for the MAC RX events
 *       (RTOS queue 2, mask 0x5FF) and drain the rings (1 / 3: rx_frame, data:
 *       rx_data_pass, mgmt: rx_mgmt_frame), ring overflow counters, re-raise
 *       when more is pending, FIFO error soft reset, TX hang watchdog.
 *   rx_stat_log(f)     stock 0x2C78  log a frame's header bytes in the 128-entry
 *                                    ring 0xC0005D48 when its byte 0x68 is 0x55
 *   rx_stat_pop(d)         stock 0x3BE6   next logged RX status entry into d
 */
#include "os.h"

#define EV(i, b)        rom_q_91e(i, b, 0, 0)

u32 rx_mgmt_frame(void)
{
	u32 R = 0xC00A9340, ok = 1, i, d, h, len, n, b, m, x, k, v;
	u16 s[4];

	i = (W(R + 28) >> 3) & 0x1FF;
	W(R + 24) = i;
	d = W(W(R + 20) + 8 * i + 4);
	h = d + 96;
	len = H(h);
	if (len <= 96) {
		ok = 0;
		goto out;
	}
	n = len - 96;
	if (n > 4096) {
		ok = 0;
		W(RX_DROPS + 20) += 1;
		goto out;
	}
	H(h) = n;
	b = rx_desc_peek();
	if (!b) {
		ok = 0;
		goto out;
	}
	B(b + 26) = 0;	/* this ring is never decrypted */
	B(b + 28) = B(d + 11);
	H(b + 2) = (H(b + 2) & ~7u) | ((W(d + 84) >> 3) & 7);
	m = (W(d + 84) >> 3) & 7;
	if (m == 0 || m == 1) {
		v = (W(d + 24) >> 24) & 0xF;
		goto st3;
	}
	if (m == 2) {
		x = W(d + 20);
		if ((x & 0x3F) < 24) {
			u32 t = (H(b + 2) & ~0x60u) | (((x >> 7) & 1) << 5);

			H(b + 2) = t;
			t = (t & 0xFFFF & ~0x80u) | (((W(d + 24) >> 7) & 1) << 7);
			H(b + 2) = t;
			v = W(d + 20) & 0x3F;
			goto st3;
		}
	} else if (m == 4) {
		if (((W(d + 24) >> 4) & 0xF) < 10) {
			u32 t = (H(b + 2) & ~0x18u) | (((W(d + 20) >> 10) & 3) << 3);

			H(b + 2) = t;
			t = (t & 0xFFFF & ~0x60u) | ((W(d + 20) & 3) << 5);
			H(b + 2) = t;
			t = (t & 0xFFFF & ~0x80u) | ((W(d + 24) & 1) << 7);
			H(b + 2) = t;
			v = (W(d + 24) >> 4) & 0xF;
			goto st3;
		}
	}
	goto common;
st3:
	B(b + 3) = v;
common:
	H(b) = n;
	B(b + 29) = 1;
	B(b + 30) = W(CUR_CHANNEL);
	B(b + 24) = B(d + 7);
	x = W(d + 44);
	s[0] = (x >> 12) & 0xFFF;
	s[1] = x & 0xFFF;
	x = W(d + 48);
	s[2] = (x >> 12) & 0xFFF;
	s[3] = x & 0xFFF;
	for (k = 0; k < 4; k++) {
		u32 y = W(d + 84) & 0xFFFFFF;
		s32 off = (signed char)B(RSSI_OFFSETS + 4 * k + 2), r = (s16)s[k];

		if (y & 0x10)
			off = (signed char)B(RSSI_OFFSETS + 4 * k + 3);
		else if (y & 0x8)
			off = (signed char)B(RSSI_OFFSETS + 4 * k + 1);
		if (r >= 2048)
			r = -((4096 - r) >> 4);
		else
			r >>= 4;
		s[k] = (u16)(r + off);
	}
	B(b + 16) = s[0];
	B(b + 17) = s[1];
	B(b + 18) = s[2];
	B(b + 19) = s[3];
	B(b + 20) = B(d + 6);
	B(b + 21) = B(d + 5);
	B(b + 22) = B(d + 4);
	B(b + 23) = W(d + 20) >> 24;
	dma_xfer(3, W(b + 4), h, n, 2);
	rx_desc_post((volatile u8 *)b);
	W(RX_DROPS + 24) += 1;
out:
	ring_fill((void *)R);
	return ok;
}

/* ring indexes: 12-bit index + wrap bit 12; drained when the index matches
 * with the opposite wrap bit (the stock encoding) */
static u32 more(u32 a, u32 b)
{
	return (a << 20) != (b << 20) || (a & 0x1000) == (b & 0x1000);
}

void rx_thread(void)
{
	for (;;) {
		u32 e, n, r;

		do
			e = rtos_q_recv(2, 0x5FF, 1);
		while (!e);
		if (e & 4) {
			W(RX_RINGS + 68) = MAC(0x410) >> 16;
			for (n = 0; more(W(RX_RINGS + 64), W(RX_RINGS + 68)); n++)
				rx_frame(1);
			MAC(0x3A0) = W(RX_RINGS + 64);
			W(0x18B60) += n;
			if (n) {
				rx_desc_post(0);
				W(RX_DROPS + 28) += 1;
			}
			MAC(0x510) = ~0x800u;
			if (MAC(0x4C4) & 0x100) {
				W(RX_DROPS + 36) += 1;
				MAC(0x4C4) = ~0x100u;
				MAC(0x510) = ~0x2000u;
			}
		}
		if (e & 1) {
			W(RX_DROPS + 32) = 0;
			W(RX_RINGS + 32) = MAC(0x3F0) >> 16;
			r = rx_data_pass();
			W(RX_DROPS + 32) = r;
			MAC(0x390) = W(RX_RINGS + 28);
			W(0x18B60) += r;
			if (r && !W(0x18B08))
				rx_desc_post(0);
			MAC(0x510) = ~0x80u;
			n = W(RX_RINGS + 28);
			if (more(n, MAC(0x3F0) >> 16))
				EV(2, 1);
			if (MAC(0x4C4) & 8) {
				W(RX_DROPS + 36) += 1;
				MAC(0x4C4) = ~8u;
				MAC(0x510) = ~0x2000u;
			}
		}
		if (e & 2) {
			W(RX_RINGS + 104) = MAC(0x418) >> 16;
			for (n = 0; more(W(RX_RINGS + 100), W(RX_RINGS + 104)); n++)
				rx_mgmt_frame();
			if (n)
				rx_desc_post(0);
			MAC(0x3A4) = W(RX_RINGS + 100);
			W(0x18B60) += n;
			MAC(0x510) = ~0x4000000u;
			if (MAC(0x4C4) & 0x10) {
				W(RX_DROPS + 36) += 1;
				MAC(0x4C4) = ~0x10u;
				MAC(0x510) = ~0x2000u;
			}
		}
		if (e & 0x80) {
			W(RX_RINGS + 140) = MAC(0x420) >> 16;
			for (n = 0; more(W(RX_RINGS + 136), W(RX_RINGS + 140)); n++)
				rx_frame(3);
			MAC(0x3A8) = W(RX_RINGS + 136);
			if (n)
				rx_desc_post(0);
			MAC(0x510) = ~0x80000000u;
			n = W(RX_RINGS + 136);
			if (more(n, MAC(0x420) >> 16))
				EV(2, 0x80);
			if (MAC(0x4C4) & 0x80) {
				W(RX_DROPS + 36) += 1;
				MAC(0x4C4) = ~0x80u;
				MAC(0x510) = ~0x2000u;
			}
		}
		if (e & 0x10) {
			mac_soft_reset();
			MAC(0x510) = ~8u;
		}
		if (e & 0x100) {
			u32 v = MAC(0x4C4);

			if (v & 8)
				EV(2, 1);
			if (v & 0x10)
				EV(2, 2);
			if (v & 0x100)
				EV(2, 4);
			if (v & 0x80)
				EV(2, 0x80);
			MAC(0x510) = ~0x2000u;
		}
		if (e & 0x20) {
			MAC(0x824) |= 0x80;
			MAC(0x824) &= ~0x80u;
		}
		if (e & 0x400) {
			if ((MAC(0x8D8) & 0x10) && (MAC(0x8B8) & 0x90)) {
				mac_soft_reset();
				W(RX_DROPS + 52) += 1;
				W(MAC_COUNTERS + 108) += 1;
			}
			MAC(0x82C) = 0x10028;
			MAC(0x510) = ~0x40u;
		}
	}
}

void rx_stat_log(volatile u8 *f)
{
	u32 n = REG32(DATA_PATH + 120), k = n & 0x7F;
	volatile u8 *e;
	volatile u8 *h = f + 104;

	if (f[104] != 0x55)
		return;
	REG32(DATA_PATH + 120) = n + 1;
	e = (volatile u8 *)(0xC0005D48 + 12 * k);
	e[1] = h[1];
	e[0] = h[0];
	*(volatile u16 *)(e + 8) = *(volatile u16 *)(h + 8);
	/* feature txs1: the frame's cookie travels inside the status word (bits
	 * 16-23) - only the words from offset 48 of a host descriptor reach the
	 * host, not the cookie byte at offset 31 */
	*(volatile u32 *)(e + 4) = (*(volatile u32 *)(h + 4) & ~0x00FF0000u) | ((u32)h[1] << 16);
	*(volatile u16 *)(e + 10) = *(volatile u16 *)(h + 10);
}

u32 rx_stat_pop(volatile u8 *d)
{
	u32 g = DATA_PATH, rd = W(g + 120), wr = W(g + 124), e;

	if (wr == rd)
		return (u32)d;
	e = 0xC0005D48 + 12 * (wr & 0x7F);
	W(g + 124) = wr + 1;
	d[31] = REG8(e + 1);
	H(d + 52) = H(e + 8);
	H(d + 54) = H(e + 10);
	W(d + 48) = W(e + 4);
	d[30] = 2;
	return (u32)d;
}
