/* statbl.c - 88W8864 station table insert / remove (stock 0x7D8A, 0x7FEA),
 * open-source.
 *
 * Station table at 0x201EC: [12] free list (stock 0x7B66 alloc, 0x7B9E
 * link), [24 + 4 b] hash buckets.  Entry e (station = e + 16): [8] next,
 * [12] prev, [24] u16 station id, [26] u16 aid, [29] index ...
 * 0x18B04 u16 = associated stations, 0x18B06 u16 flag, 0x18D54 = HT
 * stations, 0x1E930[bss] = per-BSS counts.
 */
#include "os.h"

#define STBL	0x201ECu

typedef u32 (*fn1r)(u32);
typedef u32 (*fn2r)(u32, u32);
typedef u32 (*fn3r)(u32, u32, u32);

u32 sta_insert(u8 *T)
{
	u32 slot = 0, ent = 0, e, list, q;

	if (sta_hash_find((const volatile u8 *)((u32)T), (volatile u32 *)((u32)&ent), (volatile u32 *)((u32)&slot)) != 6)
		return 7;
	e = tbl_alloc(STBL);
	if (!e)
		return 9;
	list = REG32(STBL + 24 + 4 * slot);
	T[13] = REG8(e + 29);
	ROM_MEMCLR(e + 16, 260);
	os_memcpy((void *)(e + 16), T, 6);
	REG8(e + 158) = 1;
	REG8(e + 22) = T[6];
	REG8(e + 23) = T[7];
	*(volatile u16 *)(e + 26) = *(u16 *)(T + 10);
	REG8(e + 28) = T[12];
	REG8(e + 159) = T[143];
	REG8(e + 29) = T[13];
	*(volatile u16 *)(e + 24) = T[13] + 1;
	REG8(e + 177) = 0xFF;
	REG8(e + 206) = 0xFF;
	*(volatile u16 *)(T + 8) = *(volatile u16 *)(e + 24);
	if (list) {
		for (q = list; REG32(q + 8); q = REG32(q + 8))
			;
		REG32(q + 8) = e;
		REG32(e + 8) = 0;
		REG32(e + 12) = q;
	} else {
		REG32(e + 12) = 0;
		REG32(e + 8) = 0;
		REG32(STBL + 24 + 4 * slot) = e;
	}
	list_push((void *)(STBL + 12), (void *)e);
	if (*(volatile u16 *)(e + 26))
		*(volatile u16 *)0x18B04 += 1;
	return 1;
}

/* Not in the stock: no group key for station p any more; the entry whose key slot
 * held the one of a mesh peer (os/key.c) is free again */
void key_slot_free(u8 *p)
{
	if (p[0x31] & 0x80)
		list_push((void *)STBL, (void *)(STA_TABLE + 276 * (p[0x31] & 0x3F)));
	p[0x31] = 0;
}

u32 sta_remove(u8 *mac)
{
	u8 *p = (u8 *)sta_find_ctx((const volatile u8 *)((u32)mac));
	u32 n;
	const u8 *x;

	if (!p)
		return 6;
	if (p[7] == 2) {
		n = REG8(BSS_STA_COUNT + p[143]);
		if (n)
			REG8(BSS_STA_COUNT + p[143]) = n - 1;
	}
	if (*(u16 *)(p + 10)) {
		n = *(volatile u16 *)0x18B04;
		if (n) {
			n = (n - 1) & 0xFFFF;
			*(volatile u16 *)0x18B04 = n;
			if (n == 1)
				*(volatile u16 *)0x18B06 = 0;
		}
	}
	key_slot_free(p);
	p[6] = 0;
	*(volatile u32 *)(p + 252) = 0;
	p[256] = 0;
	sta_ctx_flush(*(u16 *)(p + 8));
	x = (const u8 *)(STA_TABLE + 276 * p[13] + 58);
	if (x[0] | x[1] | x[2] | x[3]) {
		n = REG32(0x18D54);
		if (n)
			REG32(0x18D54) = n - 1;
	}
	sta_unlink(mac);
	mq_count_locked();
	return 2;
}

/* 0x82C8: per-station context (0xC00AB7F8 + 92 sid) for station sid <= 64 */
u32 sta_ctx_init(u32 macid, u32 aid, u32 sid, u8 *T)
{
	u32 c;

	if (sid > 64)
		return 1;
	c = PEER_QUEUES + 92 * sid;
	os_memcpy((void *)c, T, 6);
	REG32(c + 8) = 0;
	REG32(c + 12) = 0;
	*(volatile u16 *)(c + 22) = 0;
	REG32(c + 16) = 0;
	REG32(c + 72) = 0;
	REG32(c + 68) = 0;
	REG32(c + 24) = 0;
	REG32(c + 44) = 0;
	*(volatile u16 *)(c + 6) = 1;
	*(volatile u16 *)(c + 20) = aid;
	*(volatile u16 *)(c + 90) = macid;
	return 0;
}

/* 0x830E: copy the 33-byte rate block r into station idx, derive flags */
u32 sta_rate_blk(u32 macid, u8 *r, u32 idx)
{
	u32 e = STA_TABLE + 276 * idx, v;

	if (!r)
		return macid;
	if (*(volatile u32 *)(r + 4))
		REG8(e + 28) = 4;
	os_memcpy((void *)(e + 30), r, 33);
	v = (r[10] >> 2) & 3;
	REG32(0x18D50) = v == 1 ? 1 : 0;
	bss_mgmt_rate(macid);
	sta_slot_init(idx, (r[10] & 12) ? 1 : 0);
	return 0;	/* no caller reads it */
}

/* 0x8756: update aid / station id of the station with this MAC */
u32 sta_set_ids(u8 *mac, u32 aid, u32 sid)
{
	u32 p = sta_find_ctx((const volatile u8 *)((u32)mac));

	if (p) {
		*(volatile u16 *)(p + 10) = aid;
		*(volatile u16 *)(p + 8) = sid;
	}
	return p;
}

/* 0x876C: per-TID u16 of a station */
u32 sta_tid_set(u32 p, u32 tid, u32 v)
{
	*(volatile u16 *)(p + 2 * tid + 144) = v;
	return p + 2 * tid;
}

/* free-list header l: [0] head, [4] tail, [8] count; element: [0] prev?,
 * [4] next */

/* 0x7B66: take the element at the tail of list l (0 if empty) */
u32 tbl_alloc(u32 l)
{
	u32 e, n;

	irq_save();
	if (!REG32(l + 8)) {
		irq_restore();
		return 0;
	}
	e = REG32(l + 4);
	n = REG32(e + 4);
	if (n) {
		REG32(l + 4) = n;
		REG32(n) = 0;
	} else {
		REG32(l + 4) = 0;
		REG32(l) = 0;
	}
	REG32(e + 4) = 0;
	REG32(e) = 0;
	REG32(l + 8) = REG32(l + 8) - 1;
	irq_restore();
	return e;
}

/* 0x7BFE: unlink element e from list l */
u32 tbl_unlink(u32 l, u32 e)
{
	u32 nx, pv;

	if (!e || !REG32(l + 8))
		return 0;
	irq_save();
	nx = REG32(e + 4);
	if (nx) {
		pv = REG32(e);
		if (pv) {
			REG32(nx) = pv;
			REG32(REG32(e) + 4) = REG32(e + 4);
		} else {
			REG32(nx) = 0;
			REG32(l + 4) = REG32(e + 4);
		}
	} else {
		pv = REG32(e);
		if (pv) {
			REG32(pv + 4) = 0;
			REG32(l) = REG32(e);
		} else {
			REG32(l + 4) = 0;
			REG32(l) = 0;
		}
	}
	REG32(e) = 0;
	REG32(e + 4) = 0;
	REG32(l + 8) = REG32(l + 8) - 1;
	irq_restore();
	return e;
}

static int eq6(u32 a, u32 b)
{
	u32 i;

	for (i = 0; i < 6; i++)
		if (REG8(a + i) != REG8(b + i))
			return 0;
	return 1;
}

/* 0x7E52: take the station mac out of its hash chain, back to the free list.
 * Returns 2, or the lookup status when it is not found */
u32 sta_unlink(u8 *mac)
{
	u32 slot = 0, ent = 0, r, b, n, i;

	r = sta_hash_find((const volatile u8 *)((u32)mac), (volatile u32 *)((u32)&ent), (volatile u32 *)((u32)&slot));
	if (r)
		return r;
	b = REG32(STBL + 24 + 4 * slot);
	if (b) {
		while (!eq6(b + 16, ent + 16))	/* stock: no end-of-chain check */
			b = REG32(b + 8);
		if (b && ent) {
			if (REG32(b + 12)) {
				if (REG32(b + 8)) {
					REG32(REG32(ent + 8) + 12) = REG32(ent + 12);
					REG32(REG32(ent + 12) + 8) = REG32(ent + 8);
				} else {
					REG32(REG32(b + 12) + 8) = 0;
				}
			} else {
				n = REG32(b + 8);
				if (n) {
					REG32(n + 12) = 0;
					REG32(STBL + 24 + 4 * slot) = REG32(b + 8);
				} else {
					REG32(STBL + 24 + 4 * slot) = 0;
				}
			}
			REG32(ent + 12) = 0;
			REG32(ent + 8) = 0;
		}
	}
	for (i = 0; i < 8; i++)
		*(volatile u16 *)(ent + 160 + 2 * i) = 0;
	list_push((void *)STBL, (void *)(tbl_unlink(STBL + 12, ent)));
	return 2;
}

/* 0x87D2: flush the 5 queues of station context sid */
void sta_ctx_flush(u32 sid)
{
	u32 c = PEER_QUEUES + 92 * sid, q, p, p0;

	irq_save();
	for (q = 0; q < 5; q++)
		while ((p = REG32(c + 24 + 4 * q)) != 0) {
			p0 = REG32(p);
			REG8(p0 + 94) = 0;
			*(volatile u16 *)(p0 + 88) = 10;
			buf_free(p0);
			peer_q_unlink(sid & 0xFFFF, p, q);
			buf_free(p);
		}
	REG32(c + 16) = 0;
	REG32(c + 72) = 0;
	REG32(c + 68) = 0;
	tim_update_if(*(volatile u16 *)(c + 90), *(volatile u16 *)(c + 20), 0);
	irq_restore();
}

/* 0x7F40: MAC of every free-list element ... (list at 0x201F8), 6 bytes each */
u32 sta_macs(u8 *out)
{
	u32 p, n = 0, k;

	for (p = REG32(STBL + 12); p; p = REG32(p)) {
		for (k = 0; k < 6; k++)
			out[n + k] = REG8(p + 16 + k);
		n += 6;
	}
	return 1;
}
