/* cam.c - 88W8864 hardware address table (station CAM) with an LRU list
 * (stock 0x1619C add, 0x162D8 evict; helpers 0x163DE write, 0x163FC read),
 * open-source.
 *
 * CAM access through MAC+0x974 (command | slot, bit 31 busy), +0x978 /
 * +0x97C data.  LRU list of used slots at 0x1CAC8 (N = 0x18A98 entries,
 * oldest first), slot -> list position at 0x1CB48 (0xFF = free),
 * 0x18A94 = last slot written.  A key is the MAC: word 0 = bytes 0-3,
 * word 1 = bytes 4-5 | flags.
 */
#include "os.h"

#define LRU	0x1CAC8u
#define POS	0x1CB48u
#define CNT	REG32(0x18A98)
#define LAST	REG32(0x18A94)

u32 cam_wr(u32 a, u32 b, u32 w0, u32 w1)
{
	u32 v;

	MAC(0x978) = w0;
	MAC(0x97C) = w1;
	MAC(0x974) = a | b | 0x20000;
	do
		v = MAC(0x974);
	while ((s32)v < 0);
	return v;
}

u32 cam_rd(u32 a, u32 b, u32 *w0, u32 *w1)
{
	u32 v;

	MAC(0x974) = a | b | 0x10000;
	while ((s32)MAC(0x974) < 0)
		;
	*w0 = MAC(0x978);
	v = MAC(0x97C);
	*w1 = v;
	return v;
}

static void lru_shift(u32 from, u32 to)
{
	u32 j, t;

	for (j = from; j < to; j++) {
		t = REG8(LRU + j + 1);
		REG8(LRU + j) = t;
		REG8(POS + t) = j;
	}
}

/* 0x1619C: add / refresh the station mac (mode: 0, 3 plain, 1 with the
 * 6 flag bits of *fl, 4 ..., 5 none).  1 = added, 0 = refreshed / none */
u32 cam_add(u8 *mac, u32 mode, u8 *fl)
{
	u32 k0, k1, i, s, a, b, n, f, r7 = 0;

	if (mode == 5)
		return 0;
	os_memcpy(&k0, mac, 4);
	k1 = mac[4] | mac[5] << 8;
	for (i = 0; i < CNT; i++) {
		s = REG8(LRU + i);
		cam_rd(0, s, &a, &b);
		b &= 0xFFFF;
		if (k0 == a && k1 == b) {
			n = CNT;
			lru_shift(i, n - 1);
			REG8(LRU + n - 1) = s;
			REG8(POS + s) = n - 1;
			return 0;
		}
	}
	if (CNT == 128) {
		s = REG8(LRU);
		lru_shift(0, 127);
	} else {
		CNT = CNT + 1;
		for (s = 0; REG8(POS + s) != 0xFF; s++)
			;
	}
	if (mode == 0 || mode == 3) {
		r7 = 0x180000;
	} else if (mode == 1) {
		f = fl[0];
		r7 = (f & 3) << 20 | ((f >> 2) & 1) << 22 | ((f >> 3) & 1) << 23 |
		     ((f >> 4) & 1) << 24 | ((f >> 5) & 1) << 25 | 0x40000;
	} else if (mode == 4) {
		r7 = 0x130000;
	}
	cam_wr(0, s, k0, k1 | r7);
	LAST = s;
	n = CNT;
	REG8(LRU + n - 1) = s;
	REG8(POS + s) = n - 1;
	return 1;
}

/* 0x162D8: evict the station mac (its slot gets the own MAC); then clear
 * bit 18 of the matching key in the 31 group slots (bank 0x40000).  1 = not found */
u32 cam_evict(u8 *mac)
{
	u32 own0 = MAC(0x528), own1 = MAC(0x52C) & 0xFFFF, k0, k1, i, s, a, b, at = 128, n, k;

	os_memcpy(&k0, mac, 4);
	k1 = mac[4] | mac[5] << 8;
	for (i = 0; i < CNT; i++) {
		s = REG8(LRU + i);
		cam_rd(0, s, &a, &b);
		b &= 0xFFFF;
		if (k0 == a && k1 == b) {
			at = i & 0xFF;
			cam_wr(0, s & 0xFF, own0, own1);
			REG8(POS + (s & 0xFF)) = 0xFF;
			break;
		}
	}
	if (at == 128)
		return 1;
	n = CNT - 1;
	CNT = n;
	lru_shift(at, n);
	for (k = 1; k <= 31; k++) {
		cam_wr(0x140000, 0, 1u << k, 0);
		cam_rd(0x40000, k, &a, &b);	/* stock: 1 << 18 computed once */
		if (a == k0 && (b & 0xFFFF) == k1)
			cam_wr(0x40000, k, a, b & ~0x40000u);
		cam_wr(0x140000, 0, 0, 0);
	}
	return 0;
}

/* 0x16116: clear the CAM (128 slots, LRU / position tables), the 31 group
 * slots of banks 0x40000 / 0x80000 and the 0x300000 default */
void cam_init(void)
{
	u32 i;

	CNT = 0;
	for (i = 0; i < 128; i++) {
		cam_wr(0, i, 0, 0);
		REG8(POS + i) = 0xFF;
		REG8(LRU + i) = 0;
	}
	for (i = 1; i <= 31; i++)
		cam_wr(0x40000, i, 0, 0);
	cam_wr(0x300000, 0, 0xFFF, 0);
	for (i = 1; i <= 31; i++) {		/* stock: 1 << 18 / 1 << 19 computed once */
		cam_wr(0x40000, i, 0, 0x80000);
		cam_wr(0x80000, i, 0x7FF, 0);
	}
}
