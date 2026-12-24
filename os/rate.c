/* rate.c - 88W8864 fixed / legacy rate table helpers (stock 0xB00A-0xB6E2),
 * open-source.
 *
 * Rate table at 0xC00B577C: 8-byte entries, word 0 = [1:0] kind, [5:4]
 * bandwidth, [6] short GI, [14:8] rate index, [15] preamble, [23:16] ...;
 * byte 3 = antenna mask.  Entries 4.. (0xC00B579C) are the management /
 * multicast rates.  Legacy rate codes -> index: table at 0x18FE4 (pairs,
 * 0xFF terminated).  0x19008: [0] antenna mask, [4] u16 tx antenna set.
 */
#include "os.h"

#define BFI(w, v, lsb, n) (((w) & ~(((1u << (n)) - 1) << (lsb))) | (((v) & ((1u << (n)) - 1)) << (lsb)))

typedef u32 (*fn2r)(u32, u32);
typedef void (*fn1v)(u32);

/* 0xB058: legacy rate code -> index (*out), 1 if found */
u32 rt_code(u32 code, u8 *out)
{
	u32 i;

	for (i = 0; REG8(0x18FE4 + 2 * i) != 0xFF; i++)
		if (REG8(0x18FE4 + 2 * i) == code) {
			*out = REG8(0x18FE5 + 2 * i);
			return 1;
		}
	return 0;
}

/* 0xB65A: antenna mask */
u32 rt_ant(void)
{
	return REG8(0x19008);
}

/* 0xB00A: short GI / preamble / antenna of the 4 data rate entries; returns
 * the last entry word as stock */
u32 rt_flags(void)
{
	u32 i, w = 0, e;

	for (i = 0; i < 4; i++) {
		e = RATE_WORDS + 8 * i;
		w = REG32(e);
		w = ST32(RADIO_STATE, 0x38) == 2 ? w | 0x40 : w & ~0x40u;
		REG32(e) = w;
		REG8(e + 3) = rt_ant();
		w = BFI(REG32(e), ST32(RADIO_STATE, 0x34), 15, 1);
		REG32(e) = w;
		w = REG8(PREAMBLE_SHORT) ? w | 0x8000 : w & ~0x8000u;
		REG32(e) = w;
	}
	return w;
}

/* 0xB07E: clear the bandwidth of the legacy (kind 0) data entries; returns 4 */
u32 rt_legacy_bw(void)
{
	u32 i, w;

	for (i = 0; i < 4; i++) {
		w = REG32(RATE_WORDS + 8 * i);
		if (!(w & 3))
			REG32(RATE_WORDS + 8 * i) = w & ~0x30u;
	}
	return 4;
}

/* 0xB09A: management (entry 4) and multicast (entry 5) rates from the
 * command b: b[0x54] rate, b[0x55] HT, b[0x56] multicast legacy rate.  Rate
 * codes not in the table leave the stock index undefined (stack residue);
 * 0 here. */
void rt_mgmt(u8 *b)
{
	u32 e = RATE_WORDS + 32, w, ht = REG32(CUR_BAND);
	u8 t = 0;

	if (!b[0x55]) {
		rt_code(b[0x54], &t);
		w = REG32(e) & ~0x73u;
		REG32(e) = w;
		REG32(e) = BFI(w, ht ? (t >= 5 ? t : 5) : t, 8, 7);
	} else {
		w = REG32(e);
		w = ST32(RADIO_STATE, 0x38) == 2 ? w | 0x40 : w & ~0x40u;
		w = (w & ~3u) + 1;
		w = BFI(w, REG32(CUR_WIDTH), 4, 2);
		REG32(e) = BFI(w, b[0x54], 8, 7);
	}
	rt_code(b[0x56], &t);
	REG32(e + 8) = BFI(REG32(e + 8), ht ? (t >= 5 ? t : 5) : t, 8, 7);
}

/* 0xB6A2: tx antenna set; when it changes, re-derive every station's rates */
u32 rt_ant_set(u32 v)
{
	u32 p;

	if (*(volatile u16 *)0x1900C == v)
		return 1;
	irq_save();
	*(volatile u16 *)0x1900C = v;
	mq_reset();
	while (mq_pop(&p) == 1)
		if (*(volatile u16 *)(p + 10))
			sta_rate_init((volatile u8 *)(STA_RATES + (s32)(s16)REG8(p + 13) * 596), 0)	/* 0xAD42 */;
	irq_restore();
	return 1;
}

/* 0xB660: antenna mask v; management/multicast entries get the rate's mask
 * from stock 0x1302C, data entries v itself */
u32 rt_ant_mask(u32 v)
{
	u32 i, w;

	REG8(0x19008) = v;
	for (i = 0; i < 2; i++) {
		w = REG32(RATE_WORDS + 32 + 8 * i);
		REG8(RATE_WORDS + 32 + 8 * i + 3) = rt_cap_ok(w & 3, (w >> 8) & 0x7F);
	}
	for (i = 0; i < 4; i++)
		REG8(RATE_WORDS + 8 * i + 3) = REG8(0x19008);
	return 1;
}

/* 0xEA38: legacy rate index -> class (0 CCK, 1..3 OFDM groups) */
u32 rt_leg_cls(u32 r)
{
	if (r < 5)
		return 0;
	if (r < 9)
		return 1;
	if (r < 11)
		return 2;
	return 3;
}

/* 0xEA54: HT rate (bw 1 = 40 MHz) -> class */
u32 rt_ht_cls(u32 r, u32 bw)
{
	if (r >= 16)
		return bw == 1 ? 11 : 7;
	r &= 7;
	if (r < 4)
		return bw == 1 ? 8 : 4;
	if (r == 4)
		return bw == 1 ? 9 : 5;
	return bw == 1 ? 10 : 6;
}

/* 0xEA92: VHT mcs (bw 0/1/2+, nss) -> class from the table at 0x19158 */
u32 rt_vht_cls(u32 mcs, u32 bw, u32 nss)
{
	u32 s;

	if (nss < 2)
		s = mcs < 4 ? 0 : mcs == 4 ? 1 : mcs <= 7 ? 2 : 3;
	else
		s = (REG32(0x18AA0) && mcs > 7) ? 4 : 3;
	if (bw == 0)
		return REG8(VHT_CLASSES + s);
	if (bw == 1)
		return REG8(VHT_CLASSES + s + 5);
	return REG8(VHT_CLASSES + s + 10);
}

/* 0xEAD4: class of rate r of kind k (1 HT, 2 VHT, else legacy) */
u32 rt_cls(u32 st, u32 k, u32 r)
{
	if (k == 1)
		return rt_ht_cls(r, ST32(st, 0xE8));
	if (k == 2)
		return rt_vht_cls(r & 15, ST32(st, 0xE8), (r >> 4) & 3);
	return rt_leg_cls(r);
}

/* 0x1320E: data rate (kb/s) of a rate table word *d: [1:0] kind, [5:4]
 * bandwidth, [6] short GI, [14:8] index.  HT: table 0x19260; VHT: 12-byte
 * rows at 0x194A8 (u16 per width at byte 0 / 3 / 6, x 250); legacy 0x19470 */
u32 rt_kbps(u32 *d)
{
	u32 w = *d, k = w & 3, idx = (w >> 8) & 0x7F, row, o, bw;
	const u8 *t;

	if (k == 1)
		return REG32(0x19260 + 16 * idx + 8 * ((w >> 4) & 3) + 4 * ((w >> 6) & 1));
	if (k == 2) {
		row = MAC_RATES + 12 * (((idx >> 4) & 3) * 10 + ((w >> 8) & 15));
		t = (const u8 *)row;
		bw = (*d >> 4) & 3;
		o = bw == 0 ? 0 : bw == 1 ? 3 : 6;
		return ((t[o] | t[o + 1] << 8) * 1000) >> 2;
	}
	return REG32(0x19470 + 4 * idx);
}

/* 0x13294: 1 when rate class c is allowed by the current mode 0x19208
 * (and not masked by 0x1920C & m) */
u32 rt_allowed(u32 c, u32 m)
{
	u32 g = REG32(0x19208);

	if (!g || (REG32(0x1920C) & m))
		return 0;
	if ((c == 1 || c == 2 || c == 3) && (g == 1 || g == 3 || g == 5))
		return 1;
	if ((c == 6 || c == 10) && (g == 2 || g == 3))
		return 1;
	if ((c == 4 || c == 5 || c == 6 || c == 8 || c == 9 || c == 10) && g == 4)
		return 1;
	if (c == 0 || c == 7 || c == 11)
		return 0;
	return g == 5;
}
