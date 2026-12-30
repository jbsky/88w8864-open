/* sta.c - 88W8864 station add (stock 0x860E), open-source.
 *
 *   sta_add(macid, mac, aid, -, rates, p6, v7) -> 1 added, 10 table full,
 *   else the insert status (7: exists).  A 260-byte entry template is
 *   built on the stack and inserted into the station hash table (stock
 *   0x7D8A, which fills in the station index T[13]); then the per-station
 *   blocks are set (0x82C8, 0x830E, 0x8368).  Stock leaves most of the
 *   template uninitialised (stack residue); it is zeroed here.
 *   sta_w30(i) / sta_w34(i) stock 0x81E8 / 0x81FE  station word at +30 (u16) / +34
 *   sta_flag5(i)        stock 0x8194   bit 5 of station i's byte 0x26
 *   sta_ht40(i)            stock 0x8110   station i's 40 MHz / SGI capability bit
 *   sta_ht_cap(i, lim)     stock 0x814A   the same, gated by the HT mode level
 *   cfg_ec()               stock 0x818A   byte of the BSS state word 0xEC
 */
#include "os.h"

#define STA_E(i)	(STA_TABLE + 276 * (i))

typedef u32 (*fn1r)(u32);
typedef void (*fn3v)(u32, u32, u32);
typedef void (*fn4v)(u32, u32, u32, u32);

u32 sta_add(u32 macid, u8 *mac, u32 aid, u32 unused, u32 rates, u8 *p6, u32 v7)
{
	u32 Tw[65], r, i;
	volatile u32 *z = Tw;
	u8 *T = (u8 *)Tw;

	(void)unused;
	for (i = 0; i < 65; i++)
		z[i] = 0;
	os_memcpy(T, mac, 6);
	*(volatile u16 *)(T + 10) = aid;
	T[7] = 1;
	T[12] = 0;
	T[143] = macid;
	r = sta_insert(T);
	if (r != 1) {
		if (r != 7)
			return r;
		if (sta_remove(mac) == 6)
			return 10;
		r = sta_insert(T);
		if (r != 1)
			return r;
	}
	sta_ctx_init(macid, *(volatile u16 *)(T + 10), *(volatile u16 *)(T + 8), T);
	if (p6) {
		REG8(STA_E(T[13]) + 156) = p6[0];
		REG8(STA_E(T[13]) + 157) = v7;
	}
	if (rates)
		sta_vht_left((u8 *)rates);
	sta_rate_blk(macid, (u8 *)rates, T[13]);
	sta_rates((u8 *)rates, mac, T[13], macid, (u32)mac);
	{
		const u8 *q = (const u8 *)(STA_E(T[13]) + 58);

		if (q[0] | q[1] | q[2] | q[3])
			REG32(0x18D54) += 1;
	}
	return r;
}

/* not in the stock: a station to which the host has left no VHT rate ("iw set
 * bitrates") is an HT one, with the ladder of these */
void sta_vht_left(u8 *rates)
{
	if ((*(volatile u32 *)(rates + 24) & 0x3F) == 0x3F) {
		*(volatile u32 *)(rates + 28) = 0;
		rates[32] = 0;
	}
}

typedef u32 (*fn3r)(u32, u32, u32);

/* 0x8368: per-station HT/rate capabilities (from sta_add).  r = rate block
 * (host command + 0x16: [4] legacy rates, [20] flags, [24] MCS map, [28] HT
 * info), idx = station index.  Stock reads two registers it never set on
 * some paths - r9 and sl, i.e. sta_add's macid and mac pointer: passed in
 * as r9in / slin.  B = the stack byte stock edits bit by bit before handing
 * it to 0x1619C (uninitialised there; 0 here). */
void sta_rates(u8 *r, u8 *mac, u32 idx, u32 r9in, u32 slin)
{
	u32 r5 = 1, r6 = *(volatile u32 *)(r + 28), sl = slin, r7, r9 = r9in, x, c, v, w;
	u32 Bw = 0, a;
	volatile u32 *B = &Bw;
	u32 e = STA_E(idx);

	if (r6) {
		w = *(volatile u32 *)(r + 24);
		for (a = 8; a >= 2; a--)
			if (((w >> (2 * (a - 1))) & 3) != 3) {
				r5 = a;
				break;
			}
		sl = ((r6 >> 13) & 7) + 1;
	}
	a = rt_ant();
	r7 = a == 15 ? 4 : a == 7 ? 3 : 2;
	if (ST32(RADIO_STATE, 0x15C) == 6) {
		if (r)
			r6 = *(volatile u32 *)(r + 28);
		if (r6) {
			if ((r6 & 0x1000) && sl >= r7)
				goto L85C0;
			goto L8434;
		}
		if (r && (r[20] & 8))
			goto L85C2;
		x = *(volatile u32 *)((u32)r + 4);
		if (x && x >= 0x10000)
			goto L8434;
	} else {
		r9 = ST32(RADIO_STATE, 0x15C);
	}
	if (r9 != 1)
		goto L85BA;
L8434:
	c = sta_ht_mode(idx);
	if (c == 4) {
		if (*(volatile u32 *)(r + 28)) {
			*B = *B & 0xFF & ~4u;
			*B = *B & ~16u;
			*B = *B | 8;
			*B = *B | 32;
			goto L852C;
		}
		x = *(volatile u32 *)(r + 4);
		if (x) {
			*B = (*B & 0xFF) | 4;
			goto L8544;
		}
		goto L84AA;
	}
	c = sta_ht_mode(idx);
	if (c == 1) {
		if (*(volatile u32 *)(r + 28)) {
			*B = (*B & 0xFF) | 4;
			goto L8506;
		}
		x = *(volatile u32 *)(r + 4);
		if (x) {
			*B = (*B & 0xFF) | 4;
			goto L8544;
		}
		goto L8570;
	}
	c = sta_ht_mode(idx);
	if (c)
		goto L859A;
	if (*(volatile u32 *)(r + 28)) {
		*B = *B & 0xFF & ~4u;
		goto L8506;
	}
	x = *(volatile u32 *)(r + 4);
	if (!x)
		goto L8570;
	*B = *B & 0xFF & ~4u;
L8544:
	*B = *B & ~16u;
	*B = *B | 8;
	*B = *B & ~32u;
	if (x >= 0x10000)
		goto L8484;
	if (x <= 255)
		goto L8490;
	goto L8484;
L84AA:
	*B = *B & 0xFF & ~4u;
	*B = *B & ~32u;
	*B = *B | 16;
	*B = *B | 8;
	goto L8490;
L8506:
	*B = *B & ~16u;
	*B = *B | 8;
	*B = *B & ~32u;
L852C:
	if (r5 >= 3 || r5 >= 2)
		goto L8484;
	goto L8490;
L8570:
	*B = *B & 0xFF & ~4u;
	*B = *B | 16;
	*B = *B | 8;
	*B = *B & ~32u;
	goto L8490;
L8484:
	*B = (*B & 0xFF & ~3u) + 1;
	goto L859A;
L8490:
	*B = *B & 0xFF & ~3u;
L859A:
	if (!cam_add(mac, 1, (u8 *)B))
		cam_evict(mac);
	cam_add(mac, 1, (u8 *)B);
	v = 1;
	goto L85F0;
L85BA:
	if (r9)
		goto L85F6;
L85C0:
	if (!r)
		goto L85F6;
L85C2:
	r6 = *(volatile u32 *)(r + 28);
	if (!(((r[20] >> 3) & 1) | (r6 & 0x1000)))
		goto L85F6;
	if (!cam_add(mac, 0, (u8 *)B))
		cam_evict(mac);
	cam_add(mac, 0, (u8 *)B);
	v = 0;
L85F0:
	REG32(e + 208) = v;
	goto L85FA;
L85F6:
	REG32(e + 208) = 5;
L85FA:
	REG32(0x24918) = r6;
	x = *(volatile u32 *)(r + 24);
	REG32(0x24920) = sl;
	REG32(0x24924) = r7;
	REG32(0x24928) = r5;
	REG32(0x2491C) = x;
}

/* 0x80B0: HT / VHT mode of station idx for the current channel width */
u32 sta_ht_mode(u32 idx)
{
	u32 e = STA_E(idx), bw = REG32(CUR_WIDTH), m;
	const u8 *h = (const u8 *)(e + 58);

	if (h[0] | h[1] | h[2] | h[3]) {
		m = REG8(e + 62);
		if (m == 0)
			return 0;
		if (m == 1)
			return bw ? 1 : 0;
		if (m == 2)
			return bw < 4 ? bw & 0xFF : 4;
		if (m == 3)
			return bw >= 5 ? 5 : bw & 0xFF;
		return 4;
	}
	if ((bw >= 4 || bw == 1) && (REG8(e + 40) & 2))
		return 1;
	return 0;
}

u32 sta_w30(u32 i)
{
	return ld32u(STA_TABLE + 276 * i + 30) & 0xFFFF;
}

u32 sta_w34(u32 i)
{
	return ld32u(STA_TABLE + 276 * i + 34);
}

u32 sta_flag5(u32 i)
{
	return (REG8(STA_TABLE + 276 * i + 0x26) >> 5) & 1;
}

u32 sta_ht40(u32 i)
{
	u32 m = W(RADIO_STATE + 56), r, b;

	if (m != 2 && m != 3)
		return 0;
	r = sta_ht_mode(i);
	b = REG8(STA_TABLE + 276 * i + 40);
	return r ? (b >> 6) & 1 : (b >> 5) & 1;
}

u32 sta_ht_cap(u32 i, u32 lim)
{
	u32 m;

	if (sta_ht_mode(i) <= lim)
		return sta_ht40(i);
	m = W(RADIO_STATE + 56);
	if (m != 2 && m != 3)
		return 0;
	return (REG8(STA_TABLE + 276 * i + 40) >> 5) & 1;
}

u32 cfg_ec(void)
{
	return W(RADIO_STATE + 236) & 0xFF;
}
