/* txcrypt.c - per-frame TX encryption dispatch, open-source.
 *   tx_encrypt(fr, e)   stock 0x3A78  e = the BSS / key entry of the frame:
 *     cipher 0, WEP: key e[112..] (wep_key_slot),
 *                          host DMA engine encrypt;
 *     cipher 4 / 6 / 7:    multicast -> group key (e[51] type 1: the peer's
 *                          station context; type 0: WEP, wep_key_group),
 *                          unicast -> pairwise key (e[50] type 1);
 *                          TKIP with the 48-bit TSC of the key (incremented).
 *   Protected frames only when the BSS state byte 0x1E79B asks for it.
 */
#include "os.h"

static void tkip_encrypt(volatile u8 *fr, volatile u8 *h, volatile u8 *k, u32 mc)
{
	u32 o = mc ? 134 : 132, w = mc ? 124 : 116;

	hwc_tkip_tx(h, *(volatile u32 *)(k + w), H(k + o), H(fr + 32) & 0xF, mc ? H(k + 136) : 0);
	H(k + o) = (H(k + o) + 1) & 0xFFFF;
	if (!H(k + o))
		*(volatile u32 *)(k + w) += 1;
}

void tx_encrypt(volatile u8 *fr, volatile u8 *e)
{
	volatile u8 *h = (volatile u8 *)*(volatile u32 *)(fr + 4), *k;
	u32 c, mc, key;

	if (!e || (c = e[142]) == 1)
		return;
	if (H(fr + 106) == FR_CRYPTED)
		return;
	if (REG8(RADIO_STATE + 67) && !(H(h + 2) & 12))
		return;
	if (c == 0) {
		if (!e[112])
			return;
		irq_save();
		key = wep_key_slot(e, H(e + 114));
		if (key) {
			ret_zero();
			hwc_wep_tx(h, (const volatile u32 *)key, e[113], H(e + 114));
		}
		irq_restore();
		return;
	}
	if (c != 4 && c != 6 && c != 7)
		return;
	mc = h[6] & 1;
	if (!mc) {
		if (e[50] != 1)
			return;
		k = e;
	} else if (e[51] == 1) {
		k = (volatile u8 *)sta_find_ctx(h + 12);
	} else {
		if (e[51])
			return;
		irq_save();
		key = wep_key_group(e);
		if (key) {
			ret_zero();
			hwc_wep_tx(h, (const volatile u32 *)key, e[99], 0);
		}
		irq_restore();
		return;
	}
	irq_save();
	if (tkip_key_load(k, mc, 1)) {
		ret_zero();
		tkip_encrypt(fr, h, k, mc);
	}
	irq_restore();
}
