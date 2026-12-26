/* txsubmit.c - submit a frame to a hardware TX queue, open-source.
 *   tx_hw_submit(fr, q, a2, a3, a5)   stock 0xF802  per-AC counters, ring-full
 *     check (256-slot ring, read index via 0xC0003168, write index 0x2DE58),
 *     rate override from 0xC0003118 when set, refuse frames without a rate,
 *     put the frame in the ring (aggregation length in the index word when the
 *     queue's BA is on), post its descriptor (tx_desc_post); returns 1 if queued.
 *   tx_submit_key(fr, q, e)           stock 0x3448  submit with the key mode of e
 */
#include "os.h"

#define L1      0xC0003118u

static u32 bfi(u32 w, u32 v, u32 lsb, u32 n)
{
	u32 m = ((1u << n) - 1) << lsb;

	return (w & ~m) | ((v << lsb) & m);
}

u32 tx_hw_submit(volatile u8 *fr, s32 q, u32 a2, u32 a3, u32 a5)
{
	u32 rd, wr, w8, r8, base, f, v, idx;

	irq_save();
	if (q < 4) {
		if (!W(fr + 84) && (u32)q < 8)
			W(MAC_CTX + 4 * q) += 1;
	} else if ((u32)(q - 4) < 2) {
		W(MAC_CTX + 28 * q + 152) += 1;
	}
	rd = W(W(TXQ_READ + 4 * q));
	wr = W(0x2DE58 + 4 * q);
	w8 = wr & 0xFF;
	r8 = rd & 0xFF;
	if ((w8 >= r8 && w8 - r8 >= 252) || (w8 < r8 && r8 - w8 <= 4)) {
		W(RX_COUNTERS + 100) += 1;
		W(L1 + 40) += 1;
		goto out0;
	}
	*(volatile u16 *)(fr + 88) = q;
	base = REG32(MAC_REGS) | (q << 9);
	f = W(fr + 28);
	if (f & (1u << 22)) {
		W(L1 + 28) += 1;
	} else if (W(L1 + 24)) {
		W(fr + 28) = f | 0x1000;
		v = W(fr + 40);
		v = bfi(v, REG8(L1 + 2), 8, 7);
		v = bfi(v, REG8(L1 + 1), 0, 2);
		v = bfi(v, REG8(L1 + 0), 4, 2);
		v = bfi(v, REG8(L1 + 5), 22, 1);
		W(fr + 40) = v;
		fr[43] = REG8(L1 + 3);
		W(fr + 40) = bfi(W(fr + 40), REG8(L1 + 4), 6, 1);
	}
	f = W(fr + 28);
	if (!(f & (1u << 12)) && !W(fr + 44)) {
		W(RX_COUNTERS + 104) += 1;
		W(L1 + 32) += 1;
		goto out0;
	}
	if (q >= 8 && q != 12) {
		W(RX_COUNTERS + 108) += 1;
		W(L1 + 36) += 1;
		goto out0;
	}
	W(fr + 84) |= 1;
	if (q < 8 && W(BA_CTRL + 20 * q + 12) && !(f & (1u << 13))) {
		u32 n = ((*(volatile u16 *)(fr + 34) + 3) & ~3u) + 4;

		W(base + 2 * (wr & 0xFF)) = (u32)fr;
		idx = ((wr + 2) & 0x1FF) | (n << 12);
	} else {
		W(base + 2 * (wr & 0xFF)) = (u32)fr;
		idx = (wr + 2) & 0x1FF;
	}
	tx_desc_post(fr, q, a2, a3, idx, a5);
	W(0x2DE58 + 4 * q) = idx;
	W(RX_COUNTERS + 112) += 1;
	irq_restore();
	return 1;
out0:
	irq_restore();
	return 0;
}

/* stock 0x3448: submit with the frame's key mode - protected frames of a BSS
 * whose pairwise / group cipher is the hardware path (type 2) go with a3 = 0
 * and the key index H(e + 8), others with a3 = 1.  Not in the stock: so do
 * the frames that the host has encrypted itself (os/txhost.c) */
u32 tx_submit_key(volatile u8 *fr, s32 q, volatile u8 *e)
{
	u32 h = *(volatile u32 *)(fr + 4), b = e[143], k = 0;

	if ((*(volatile u16 *)(h + 2) & 0x4000) && e && e[142] != 1 &&
	    *(volatile u16 *)(fr + 106) != FR_CRYPTED) {
		k = *(volatile u16 *)(e + 8);
		if (e[50] == 2 || e[51] == 2)
			return tx_hw_submit(fr, q, k & 0xFFFF, 0, b);
	}
	return tx_hw_submit(fr, q, k & 0xFFFF, 1, b);
}
