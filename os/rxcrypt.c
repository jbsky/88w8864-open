/* rxcrypt.c - per-frame RX decryption dispatch, open-source.
 *   rx_decrypt(h, dst, e, hl)   stock 0x5738  mirror of tx_encrypt for a received
 *     protected frame h (length H(h)): cipher 0 / group block -> host DMA engine
 *     decrypt; pairwise / group key (type 1) -> TKIP receive with the Michael state of each fragment;
 *     type 2 -> CCMP by a DMA descriptor (hwc_ccmp_rx_dma).  Too-short frames are counted at
 *     0xC0003020 (+0 / +4 / +8).  Strips the MIC / IV from the length.
 *     Returns 0 ok, 1 skipped, 2 / 4 / status / 16 on error (as stock).
 */
#include "os.h"

static u32 wep_decrypt(volatile u8 *h, u32 dst, u32 key, u32 wide)
{
	u32 r;

	ret_zero();
	r = hwc_wep_rx(h, dst, (volatile u8 *)key, wide);
	if (!r) {
		H(h) = H(h) - 8;
		irq_restore();
		return 0;
	}
	hif_c2c_set(0x100);
	irq_restore();
	return 4;
}

u32 rx_decrypt(volatile u8 *h, u32 dst, volatile u8 *e, u32 hl)
{
	u32 len = H(h), c, mc, k, r;

	if (!(H(h + 2) & 0x4000) || !e || (c = e[142]) == 1)
		return 0;
	if (c == 0) {
		if (!e[112])
			return 0;
		irq_save();
		if (len <= 40) {
			REG32(RX_DROPS) += 1;
			goto skip;
		}
		k = wep_key_slot(e, h[35] >> 6);
		if (!k)
			goto skip;
		return wep_decrypt(h, dst, k, e[113]);
	}
	if (c != 4 && c != 6 && c != 7)
		return 0;
	mc = h[6] & 1;
	if (mc ? e[51] == 1 : e[50] == 1) {
		irq_save();
		if (len <= 44) {
			REG32(RX_DROPS + 4) += 1;
			goto skip;
		}
		if (!tkip_key_load(e, mc, 0))
			goto skip;
		ret_zero();
		r = hwc_tkip_rx(h, dst, hl);
		if (!r) {
			u32 n = (H(h) - 12) & 0xFFFF;

			H(h) = n;
			if (!(H(h + 2) & 0x400))
				H(h) = n - 8;
		} else if (r & 12) {
			hif_c2c_set(0x100);
		} else if (r & 2) {
			r = 2;
		}
		irq_restore();
		return r;
	}
	if (mc && !e[51]) {
		irq_save();
		if (len <= 40) {
			REG32(RX_DROPS) += 1;
			goto skip;
		}
		k = wep_key_group(e);
		if (!k)
			goto skip;
		return wep_decrypt(h, dst, k, e[99]);
	}
	if (e[50] != 2 && e[51] != 2)
		return 1;
	if (len <= 48) {
		REG32(RX_DROPS + 8) += 1;
		return 1;
	}
	if (!ccmp_key_of(e, mc))
		return 1;
	/* a mesh peer's group frame: its own key slot instead of the BSS one
	 * (hwc_ccmp_rx_dma uses slot a5 + 64 for group frames) */
	r = hwc_ccmp_rx_dma(h, dst, hl, H(e + 8),
			 mc && (e[0x31] & 0x80) ? (u32)(e[0x31] & 0x3F) - 64
						: (u32)e[143]);
	if (r == 0 || r == 0xFFFFFFFF) {
		H(h) = H(h) - 16;
		return 0;
	}
	return 16;
skip:
	irq_restore();
	return 1;
}
