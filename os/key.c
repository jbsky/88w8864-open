/* key.c - 88W8864 station key install / remove (stock 0x766E, 0x7638), open-source.
 *
 * k = key command block (from the host SET_KEY command, k + 0x3A = peer
 * MAC): [2] u16 type (0 WEP, 1 TKIP, 2 CCMP), [4] u32 flags (bit 3
 * pairwise, bit 6 rx/tx MIC sequence, bit 24 WEP default index, bit 25
 * TKIP MIC keys), [8] u32 index, [12] u16 length, [14] key, [30]/[38] TKIP
 * MIC keys, [52] u16 + [54] u32 sequence.  sta = station entry (or 0:
 * looked up by MAC, stock 0x7EE8).  CCMP keys are also copied to the
 * hardware key table at 0xC00BA21C.
 *   tkip_key_load(e, s, k) stock 0x78D2  load the pairwise / group key block of
 *                                       entry e (type 1, TKIP) into the cipher engine
 *   wep_key_group(e)              stock 0x7820  WEP key of the group: IV from the MAC clock + e[0x54..], at 0x1C488
 *   wep_key_slot(e, k)           stock 0x7862  same with the WEP key k of e
 *   ccmp_key_of(e, sel)              stock 0x78A8  CCMP key of e (group when sel), 0 when none
 */
#include "os.h"

#define WEP_KEY   0x1C488u

#define KEYTBL	0xC00BA21Cu
#define STBL	0x201ECu

typedef u32 (*fn2r)(u32, u32);

static u32 rd32u(const u8 *p)
{
	return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24;
}

void key_set(u8 *k, u8 *sta)
{
	u32 own = sta != 0, type, fl, len;
	u8 *e = sta;

	if (!own)
		e = (u8 *)sta_find_ctx((const volatile u8 *)((u32)k + 0x3A));
	if (!e)
		return;
	type = *(u16 *)(k + 2);
	len = *(u16 *)(k + 12);
	if (type == 0) {
		u32 i;

		e[0x8E] = 0;
		i = *(u32 *)(k + 8);
		if (i >= 4)
			return;
		e[0x71] = len == 13;
		if (*(u32 *)(k + 4) & 0x1000000)
			*(volatile u16 *)(e + 0x72) = i;
		e[0x70] = 1;
		os_memcpy(e + i * 16 + 48, k + 14, len);
		return;
	}
	if (type != 1 && type != 2)
		return;
	e[0x8E] = 7;
	fl = *(u32 *)(k + 4);
	if (fl & 8) {				/* pairwise */
		if (own)
			return;
		e[0x30] = (fl >> 3) & 1;
		e[0x32] = type;
		if (!*(u16 *)(k + 12))
			return;
		if (type == 1) {
			os_memcpy(e + 52, k + 14, 16);
			if (*(u32 *)(k + 4) & 0x2000000) {
				os_memcpy(e + 68, k + 30, 8);
				os_memcpy(e + 76, k + 38, 8);
			}
			if (*(u32 *)(k + 4) & 0x40) {
				*(volatile u32 *)(e + 116) = rd32u(k + 54);
				*(volatile u16 *)(e + 132) = *(u16 *)(k + 52);
			}
		} else {
			u8 *h = (u8 *)(KEYTBL + *(u16 *)(e + 8) * 16 - 16);

			os_memcpy(e + 52, k + 14, 16);
			os_memcpy(h, k + 14, 16);
		}
		return;
	}
	/* feature gtk1: a mesh peer's group key (RX group key, flag 2) has no
	 * hardware slot of its own - the only group slot of the BSS (KEYTBL +
	 * macid) holds our transmit key, which it would overwrite.  Left out of
	 * the hardware: the peer's group frames reach the host raw. */
	if (fl & 2) {
		/* feature gtk3: a driver that knows of it (flags bits 8..15 not zero) gets the
		 * unicast key slot of a station for this key; e[0x31] = 0x80 |
		 * slot tells rx_decrypt.  The driver gives a number there, but
		 * its numbers are not ours: up to 7.2.240.40 that slot could be
		 * the one of a station, whose pairwise key it replaced.  Take an
		 * entry out of the free stations, until the peer or its key goes
		 * (key_slot_free). */
		u32 s = e[0x31], n;

		if (type != 2 || !*(u16 *)(k + 12) || !(fl & 0xFF00))
			return;
		if (!(s & 0x80)) {
			n = tbl_alloc(STBL);
			if (!n)
				return;
			s = 0x80 | REG8(n + 29);
		}
		os_memcpy(e + 84, k + 14, 16);
		os_memcpy((u8 *)(KEYTBL + (s & 0x3F) * 16), k + 14, 16);
		e[0x33] = type;
		e[0x31] = s;
		return;
	}
	key_slot_free(e);
	e[0x31] = 1;				/* group */
	e[0x33] = type;
	*(volatile u16 *)(e + 0x88) = *(u32 *)(k + 8) > 3 ? 0 : *(u32 *)(k + 8) & 3;
	if (!*(u16 *)(k + 12))
		return;
	if (type == 1) {
		os_memcpy(e + 84, k + 14, 16);
		if (*(u32 *)(k + 4) & 0x2000000) {
			os_memcpy(e + 100, k + 30, 8);
			os_memcpy(e + 108, k + 38, 8);
		}
		if (*(u32 *)(k + 4) & 0x40) {
			*(volatile u32 *)(e + 124) = rd32u(k + 54);
			*(volatile u16 *)(e + 134) = *(u16 *)(k + 52);
		}
	} else {
		u8 *h = (u8 *)(KEYTBL + e[0x8F] * 16 + 0x400);

		os_memcpy(e + 84, k + 14, 16);
		os_memcpy(h, k + 14, 16);
	}
}

void key_del(u8 *k)
{
	u8 *e = (u8 *)sta_find_ctx((const volatile u8 *)((u32)k + 0x3A));
	u32 type;

	if (!e)
		return;
	type = *(u16 *)(k + 2);
	if (type != 1 && type != 2)
		return;
	if (*(u32 *)(k + 4) & 8)
		e[0x30] = 0;
	if (*(u32 *)(k + 4) & 6)
		key_slot_free(e);
}

static u32 wep_key_build(const volatile u8 *src, u32 t)
{
	u32 n, v, i;

	if (t == 0)
		n = 8;
	else if (t == 1)
		n = 16;
	else
		return 0;
	v = REG32(CLOCK_US);
	REG8(WEP_KEY) = v >> 16;
	REG8(WEP_KEY + 1) = v >> 8;
	REG8(WEP_KEY + 2) = v;
	for (i = 0; i < n - 3; i++)
		REG8(WEP_KEY + 3 + i) = src[i];
	return WEP_KEY;
}

u32 tkip_key_load(volatile u8 *e, u32 s, u32 k)
{
	if (s) {
		if (!e[0x31] || e[0x33] != 1)
			return 0;
		hwc_tkip_key((const volatile u32 *)(e + (k ? 100 : 108)), (const void *)(e + 84));
	} else {
		if (!e[0x30] || e[0x32] != 1)
			return 0;
		hwc_tkip_key((const volatile u32 *)(e + (k ? 68 : 76)), (const void *)(e + 52));
	}
	return 1;
}

u32 wep_key_group(volatile u8 *e)
{
	if (!e)
		return 0;
	return wep_key_build(e + 0x54, e[0x63]);
}

u32 wep_key_slot(volatile u8 *e, u32 k)
{
	if (!e)
		return 0;
	return wep_key_build(e + 16 * k + 0x30, e[0x71]);
}

u32 ccmp_key_of(volatile u8 *e, u32 sel)
{
	if (sel)
		return e[0x31] && e[0x33] == 2 ? (u32)e + 0x54 : 0;
	return e[0x30] && e[0x32] == 2 ? (u32)e + 0x34 : 0;
}
