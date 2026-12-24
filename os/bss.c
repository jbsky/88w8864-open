/* bss.c - 88W8864 AP BSS start (stock 0x97C0), open-source.
 *
 *   bss_start(id, bss)  BSS id (< 16), bss = its configuration block
 *   (0xC00B1818 + 0x13F id): checks it, programs the BSS registers,
 *   the beacon/TBTT block (MAC 0x300, 0x700) and enables the MAC.
 * Byte globals at 0xC000307C: [1] first start pending, [2..3] from the
 * configuration, [3] flags (only bit 2 is kept).
 *   bss_cnt4()             stock 0xB69C   word 0x1900C (u16)
 */
#include "os.h"

typedef void (*fn0v)(void);
typedef void (*fn1v)(u32);
typedef void (*fn2v)(u32, u32);
typedef void (*fn3v)(u32, u32, u32);
typedef void (*fn4v)(u32, u32, u32, u32);

u32 bss_start(u32 id, u8 *bss)
{
	u32 v;

	if (REG8(RADIO_STATE + 0x40))
		bcn_tmpl(id & 0xFF, bss);
	if (bss[0x26] != 1 || !(bss[0x27] | bss[0x28] << 8) || !bss[0x29])
		return 1;
	bss_rates(bss);
	REG8(BSS_GLOBALS + 2) = bss[0x3B];
	REG8(BSS_GLOBALS + 3) = bss[0x3C];
	v = REG8(BSS_GLOBALS + 3) & ~(1u | 2 | 8 | 16 | 32);
	REG8(BSS_GLOBALS + 3) = v;
	REG8(BSS_GLOBALS + 3) = v & ~(0x40u | 0x80);
	ssid_set(REG8(RADIO_STATE + 0x40) ? 0 : bss + 6);
	mac_addr_set(bss);
	mac2_set(bss);
	bss_hw_start(RADIO_STATE, id, 0, bss);
	*(volatile u16 *)(BCN_INTERVALS + 2 * id) = bss[0x27] | bss[0x28] << 8;
	bcn_intervals();
	bss_dtim(id, bss[0x29], bss[0x29]);
	if (REG8(BSS_GLOBALS + 1))
		mac_600_set(0, 0);
	bcn_tmpl(id & 0xFF, bss);
	MAC(0x300) = (MAC(0x300) & ~15u) | 10;
	mac_500_set(0);
	MAC(0x300) |= 0x1308;
	MAC(0x300) |= 2;
	MAC(0x300) &= ~0x100u;
	MAC(0x700) |= 0x20;
	if (*(volatile u16 *)(RADIO_STATE + 0x1B6))
		mac_300_b2(1);
	ST32(RADIO_STATE, 0xD8) = (REG8(BSS_GLOBALS + 3) & 4) ? 9 : 20;
	slot_timing(RADIO_STATE);
	if (REG8(BSS_GLOBALS + 1)) {
		REG32(CLOCK_US) = 0;
		MAC(0x604) = 0;
		MAC(0x608) = 0;
		MAC(0x60C) = 0;
	}
	MAC(0x824) |= 4;
	MAC(0x2D0) |= 8;
	MAC(0x2D4) |= 0x40000;
	MAC(0x2D4) |= 0x80000;
	MAC(0x2D4) |= 0x400000;
	MAC(0x304) |= 0x1000000;
	bss_mgmt_rate(id);
	if (REG8(BSS_GLOBALS + 1)) {
		mac_640_set(0x1BB);
		REG8(BSS_GLOBALS + 1) = 0;
	} else {
		mac_640_set(0x1B8);
	}
	mac_644_set(1);
	return 0;
}

/* 0x8C6C: rate (500 kb/s units) -> index in the 13-entry table at
 * 0xC00030E8, 15 if absent */
u32 bss_rate_idx(u32 v)
{
	u32 i;

	for (i = 0; i < 13; i++)
		if (*(volatile u16 *)(0xC00030E8u + 2 * i) == v)
			return i;
	return 15;
}

#define RS	0xC00B2C20u		/* supported rates copy (14) */
#define RX	(RS - 14)		/* extended rates copy (14) */
#define IE1	(RS + 80)		/* Supported Rates IE (1, n, up to 8) */
#define IE2	(RS - 24)		/* Extended Supported Rates IE (50, n, ...) */
#define G32(o)	REG32(BSS_GLOBALS + (o))

/* 0x8C84: rate IEs of the BSS from its configuration (bss[61..74]
 * supported, bss[75..88] extended); min / max rate indexes in BG+52..80 */
void bss_rates(u8 *bss)
{
	u32 i, j, m, n, k, v, c, na = 0, nb = 0;

	G32(52) = 0;
	G32(56) = 108;
	G32(76) = 0;
	G32(60) = 2;
	ROM_MEMCLR(RS, 14);
	os_memclr((void *)RX, 14);
	for (i = 0; i < 14; i++) {
		if ((u32)(bss[61 + i] - 2) > 125)
			break;
		k = bss_rate_idx(bss[61 + i]);
		if (k >= 14)
			continue;
		REG8(RS + i) = bss[61 + i];
		v = REG8(RS + i);
		if (v <= G32(56)) {
			G32(52) = k;
			G32(56) = v;
		}
		if (v >= G32(60)) {
			G32(60) = v;
			G32(76) = k;
		}
	}
	G32(64) = 0;
	G32(68) = 108;
	G32(72) = 2;
	G32(80) = 0;
	G32(32) = i;
	for (i = 0; i < 14; i++) {
		if ((u32)(bss[75 + i] - 2) > 125)
			continue;
		k = bss_rate_idx(bss[75 + i]);
		if (k >= 14)
			continue;
		REG8(RX + i) = bss[75 + i];
		v = REG8(RX + i);
		if (v <= G32(68)) {
			G32(64) = k;
			G32(68) = v;
		}
		if (v >= G32(72)) {
			G32(72) = v;
			G32(80) = k;
		}
	}
	G32(36) = 14;
	ROM_MEMCLR(IE1, 10);
	ROM_MEMCLR(IE2, 10);
	REG8(IE1) = 1;
	REG8(IE2) = 50;
	for (j = 0; j < 14; j++) {
		c = REG8(RX + j);
		if (!c)
			continue;
		n = G32(32);
		for (m = 0; m < n; m++)
			if (REG8(RS + m) == c) {
				if (na < 8)
					REG8(IE1 + 2 + na++) = c | 0x80;
				else
					REG8(IE2 + 2 + nb++) = c | 0x80;
				break;
			}
		if (m == n) {
			if (na < 8)
				REG8(IE1 + 2 + na++) = c;
			else
				REG8(IE2 + 2 + nb++) = c;
		}
	}
	REG8(IE1 + 1) = na;
	REG8(IE2 + 1) = nb;
	if (*(volatile u32 *)(bss + 312) == 4) {
		for (m = 0; m < REG8(IE1 + 1); m++) {
			v = REG8(IE1 + 2 + m);
			REG8(IE1 + 2 + m) = (v & 0x80) | (v & 0x7F) >> 1;
		}
		for (m = 0; m < REG8(IE2 + 1); m++) {
			v = REG8(IE2 + 2 + m);
			REG8(IE2 + 2 + m) = (v & 0x80) | (v & 0x7F) >> 1;
		}
	}
}

/* 0x8E42: BSS id short preamble flag and the slot time (9 / 20 us) */
void bss_preamble(u32 id, u32 on)
{
	u32 e = BSS_TABLE + 319 * id, c = REG8(e + 60);

	REG32(BCN_PENDING + 4 * id) = e;
	if (on) {
		REG8(e + 60) = c | 4;
		ST32(RADIO_STATE, 0xD8) = 9;
	} else {
		REG8(e + 60) = c & ~4u;
		ST32(RADIO_STATE, 0xD8) = 20;
	}
	slot_timing(RADIO_STATE);
}

/* 0x8E80: BSS capability word v (bit 1: long slot); upd: apply */
void bss_cap(u32 id, u32 v, u32 upd)
{
	REG32(BSS_GLOBALS + 48) = v;
	if (upd)
		bss_preamble(id, !(v & 2));
	REG32(BCN_PENDING + 4 * id) = BSS_TABLE + 319 * id;
	mac_514_bits(1u << 27, 1);
}

typedef u32 (*fn4r)(u32, u32, u32, u32);

/* 0x101DE: hardware side of a BSS start.  st = radio state, id = BSS,
 * a: skip 0xFF94, mac = BSS MAC.  Returns id (-1 when st[0x2C] is 0). */
u32 bss_hw_start(u32 st, u32 id, u32 a, u8 *mac)
{
	u8 cur[8];

	if (!ST32(st, 0x2C))
		return 0xFFFFFFFF;
	MAC(0xE84) = (MAC(0xE84) & ~0xFFFu) | 0x500;
	if (REG32(0xC0003120))
		MAC(0x868) |= 16;
	bss_mac_get(id, cur);
	if (!(mac[0] == cur[0] && mac[1] == cur[1] && mac[2] == cur[2] &&
	      mac[3] == cur[3] && mac[4] == cur[4] && mac[5] == cur[5])) {
		REG32(0x80002064) |= 12;
		bss_mac_set(0, mac, 0, id);
		if (!a)
			bss_disable(id);
		MAC(0x37C) = 0;
	}
	bss_enable(id);
	return id;
}

/* 0xFD00: DTIM period / count of BSS id (MAC+0x610.. for the current one) */
void bss_dtim(u32 id, u32 period, u32 cnt)
{
	u32 p = RADIO_STATE + id;

	if (id > 7) {
		u32 v = REG8(p + 380);

		REG8(p + 388) = v;
		REG8(p + 443) = v - 1;
		return;
	}
	REG8(p + 388) = period;
	REG8(p + 443) = cnt - 1;
	irq_save();
	if (REG8(0x191E8)) {
		MAC(0x648) = id & 7;
		MAC(0x620) = period;
		MAC(0x610) = cnt;
	} else {
		MAC(0x620) = period;
	}
	irq_restore();
}

/* 0x1019A: stop BSS id (mac = its MAC): clear its register MAC when it
 * matches, mark the slot */
void bss_stop(u32 id, u8 *mac)
{
	u32 k = REG8(BSS_SLOTS + id), i;
	u8 cur[8];

	if (k == 0xFF)
		return;
	bss_disable(k);
	bss_mac_get(k, cur);
	if (mac[0] == cur[0] && mac[1] == cur[1] && mac[2] == cur[2] &&
	    mac[3] == cur[3] && mac[4] == cur[4] && mac[5] == cur[5])
		for (i = 0; i < 6; i++)
			REG8(0xC00B8004u + k + 32 * i) = 0;
	REG8(BSS_SLOTS + id) = id;
}

typedef u32 (*fn0r)(void);
typedef u32 (*fn1r_)(u32);

static u32 bit(u32 n)			/* ARM lsl by register: >= 32 gives 0 */
{
	return n < 32 ? 1u << n : 0;
}

/* 0xFE74: enable BSS id (0xFF: none) */
u32 bss_enable(u32 id)
{
	u32 v;

	if (id == 255)
		return 255;
	id &= 0xFF;
	REG8(RADIO_STATE + 404 + id) |= 1;
	if (id < 8) {
		if (REG8(RADIO_STATE + 441) > id)
			REG8(RADIO_STATE + 441) = id;
		MAC(0x2F4) = MAC(0x2F4) | bit(id & 7) | 0x100;
	} else {
		v = REG8(RADIO_STATE + 442);
		if (v > id || v < 8)
			REG8(RADIO_STATE + 442) = id;
	}
	MAC(0x380) = bit(id) | MAC(0x380);
	bss_minmax();
	bss_bcn_trim();
	return mac_radio_en(1);
}

/* 0xFF94: disable BSS id; the lowest enabled id moves to the next one */
u32 bss_disable(u32 id)
{
	u32 j;

	if (id == 255)
		return 255;
	id &= 0xFF;
	if (id < 8) {
		if (REG8(RADIO_STATE + 441) == id)
			for (j = id + 1; j < 8; j++)
				if (REG8(RADIO_STATE + 404 + j) & 1) {
					REG8(RADIO_STATE + 441) = j;
					break;
				}
		MAC(0x2F4) &= ~bit(id & 7);
	} else if (REG8(RADIO_STATE + 442) == id) {
		for (j = id + 1; j < 16; j++)
			if (REG8(RADIO_STATE + 404 + j) & 1) {
				REG8(RADIO_STATE + 442) = j;
				break;
			}
	}
	REG8(RADIO_STATE + 404 + id) &= ~1u;
	MAC(0x380) &= ~bit(id);
	bss_minmax();
	bss_bcn_trim();
	bcn_intervals();
	return 0;	/* no caller reads it */
}

/* 0x10070: MAC of BSS register block idx: slot from the free bits of
 * MAC+0x380 (mode 1, block type 32) or the given slot (mode 0); then the
 * 6 x 32-byte block is pushed to MAC+0x35C.. with the MAC paused.
 * Returns the slot (-1 none), or mac when nothing was written. */
u32 bss_mac_set(u32 idx, u8 *mac, u32 mode, u32 slot)
{
	u32 B = 0xC00B8000u, base = B + 192 * idx, r4 = (u32)mac, s, m, j, k, w, p;

	irq_save();
	if (REG32(B + 4 * idx) == 32) {
		if (mac) {
			if (mode != 1) {
				irq_restore();
				return 0xFFFFFFFF;
			}
			m = MAC(0x380);
			for (s = REG8(0x191E8 + idx); s < 32; s++)
				if (!(bit(s) & m))
					break;
			if (s >= 32) {
				irq_restore();
				return 0xFFFFFFFF;
			}
			for (j = 0; j < 6; j++)
				REG8(base + s + 32 * j + 4) = mac[j];
			r4 = s;
		}
	} else if (mac && !mode) {
		for (j = 0; j < 6; j++)
			REG8(base + slot + 32 * j + 4) = mac[j];
		r4 = slot;
	}
	w = MAC(0x300);
	MAC(0x300) = w & ~8u;
	delay(5);
	p = base + 4;
	for (k = 0; k < 6; k++, p += 32) {
		MAC(0x35C) = REG32(p);
		MAC(0x360) = REG32(p + 4);
		MAC(0x364) = REG32(p + 8);
		MAC(0x368) = REG32(p + 12);
		MAC(0x36C) = k | 0x208;
		MAC(0x35C) = REG32(p + 16);
		MAC(0x360) = REG32(p + 20);
		MAC(0x364) = REG32(p + 24);
		MAC(0x368) = REG32(p + 28);
		MAC(0x36C) = k | 0x210;
	}
	MAC(0x300) = w;
	irq_restore();
	return r4;
}

/* 0xFDBE: highest enabled BSS of 17..32 / 1..16 (MAC+0x380) into
 * 0x191E9 / 0x191E8, flags in MAC+0x370 */
u32 bss_minmax(void)
{
	u32 m, n, v;

	REG8(0x191E8) = 0;
	REG8(0x191E9) = 0;
	m = MAC(0x380);
	for (n = 32; n > 16; n--)
		if (m & (1u << (n - 1))) {
			REG8(0x191E9) = n - 16;
			break;
		}
	for (n = 16; n; n--)
		if (m & (1u << (n - 1))) {
			REG8(0x191E8) = n;
			break;
		}
	v = MAC(0x370);
	v = REG8(0x191E8) ? v | 4 : v & ~4u;
	MAC(0x370) = v;
	if (REG8(0x191E9)) {
		v |= 2;
		MAC(0x370) = v;
	}
	return v;
}

/* 0xFE2C: clear the beacon enables of BSS above the highest one */
u32 bss_bcn_trim(void)
{
	u32 n = REG8(0x191E8), v;

	if (n <= 4) {
		for (; n < 4; n = (n + 1) & 0xFF)
			MAC(0x2F4) &= ~(1u << n);
		v = 3;
	} else {
		for (; n < 8; n = (n + 1) & 0xFF)
			MAC(0x2F4) &= ~(1u << n);
		v = 7;
	}
	MAC(0x2E0) = v;
	return v;
}

u32 bss_cnt4(void)
{
	return H(0x1900C);
}
