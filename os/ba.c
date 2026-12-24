/* ba.c - 88W8864 Block-Ack session engine (stock 0x1444E-0x1482E), open-source.
 *
 * Four hardware BA reorder slots; REG8(0xC0004DC8 + i) maps BA stream i to a
 * slot k (< 4), whose registers sit at MAC 0xA00 + 0x100 k (k = 2, 3 at 0x1C00,
 * 0x1D00).  The software table of streams is at 0x2E6B0, 1336 bytes each.
 *   ba_seq_get(e, t)       stock 0x8776   ba_seq_inc(e, t)  stock 0x8780
 *   ba_tbl_rd(i, pa, pb)  stock 0xF090  read reorder table entry i
 */
#include "os.h"

#define BA_MAP(i)	REG8(0xC0004DC8u + (i))
#define BA_ENT(i)	(BA_STREAMS + 1336 * (i))

typedef void (*fn0v)(void);
typedef void (*fn1v)(u32);
typedef void (*fn3v)(u32, u32, u32);

static int eq6(u32 a, const u8 *b)
{
	const u8 *p = (const u8 *)a;
	u32 i;

	for (i = 0; i < 6; i++)
		if (p[i] != b[i])
			return 0;
	return 1;
}

/* 0x1444E: 0 if a stream (peer, tid, local) already exists, 1 otherwise */
u32 ba_free(const u8 *peer, u32 tid, const u8 *own)
{
	u32 i;

	for (i = 0; i < 4; i++) {
		u32 e = BA_ENT(i);

		if (eq6(e + 0x518, peer) && eq6(e + 0x52D, own) && REG8(e + 0x51F) == tid)
			return 0;
	}
	return 1;
}

static const u16 ba_win_reg[4] = { 0xA60, 0xB60, 0x1C60, 0x1D60 };

/* 0x14496: reorder window start / size of stream i */
void ba_win(u32 i, u32 n)
{
	u32 k = BA_MAP(i);

	if (k > 3)
		return;
	MAC(ba_win_reg[k]) = n << 4;
	MAC(ba_win_reg[k] + 4) = ((n - 1) << 20) >> 16;
}

/* 0x144DC: pulse the slot reset bit, clear the window */
void ba_start(u32 i)
{
	u32 k = BA_MAP(i), bit;

	if (k > 3) {
		txq_flush(i);
		return;
	}
	ba_clear(k);
	bit = 0x10000000u << k;
	MAC(0xAC0) |= bit;
	delay(1);
	MAC(0xAC0) &= ~bit;
	delay(1);
	ba_win(i, 0);
	delay(1);
}

/* 0x1458E: 1 when the slot of stream i is idle (read == write pointers) */
u32 ba_idle(u32 i)
{
	u32 k = BA_MAP(i), a, b, c;

	if (k > 3)
		return REG8(BA_ENT(i) + 0x520) == 0;
	if (k < 2) {
		c = MAC_REGS + 256 * k;
		a = REG32(c + 0xA70);
		b = REG32(c + 0xA74);
		if (a << 23 != b << 23)
			return 0;
		a = REG32(c + 0xA78);
		b = REG32(c + 0xA7C);
		if (a << 23 != b << 23)
			return 0;
		c = MAC_REGS + 8 * k;
		b = REG32(c + 0x64);
		a = REG32(c + 0x60);
	} else {
		c = 0x8000B000u + 256 * k;
		a = REG32(c + 0xC70);
		b = REG32(c + 0xC70);
		if (a << 23 != b << 23)
			return 0;
		a = REG32(c + 0xC78);
		b = REG32(c + 0xC78);
		if (a << 23 != b << 23)
			return 0;
		c = MAC_REGS + 8 * k;
		b = REG32(c + 0x74);
		a = REG32(c + 0x70);
	}
	return b << 23 == a << 23;
}

/* 0x1461E: disable the slot of stream i */
void ba_stop(u32 i)
{
	u32 k = BA_MAP(i);

	if (k > 3)
		return;
	MAC(0xACC) &= ~(0x80000u << (4 * k));
	MAC(0xAC0) &= ~(1u << k);
}

/* 0x14698: program slot of stream i for peer / tid, window win;
 * L = the BA descriptor frame (L[2..5] start sequence info). Returns i, or
 * 255 when stream i has no hardware slot. */
u32 ba_setup(u32 macid, const u8 *peer, u32 tid, u32 win, u32 i, const u8 *L)
{
	u32 k = BA_MAP(i), r, t;

	/* as the chip runs stock: it rewrites 0x1469C cmp #0x3e into cmp #0x40,
	 * so 63 and 64 go through and only a larger window is cut to 62 */
	if (win > 64)
		win = 62;
	if (k > 3)
		return 255;
	irq_save();
	os_memcpy(&t, L + 2, 4);
	MAC(0xACC) |= 0x80000u << (4 * k);
	MAC(0xAC0) |= 0x11000001u << k;
	ba_tbl_wr(0x118 + 2 * k, *(const u32 *)peer, *(const u16 *)(peer + 4) | tid << 28);
	ba_tbl_wr(0x119 + 2 * k, *(const u32 *)L << 16, t);
	r = MAC_REGS + (k < 2 ? k << 8 : (k == 2 ? 0x1200 : 0x1300)) + 0xA30;
	REG32(r) = 30;
	REG32(r + 8) = 0x48000;
	REG32(r + 20) = win - 1;
	REG32(r + 16) = win;
	bss_mgmt_rate(macid);
	REG32(r + 32) = 22;
	MAC(0xAF8) = 0x1E8480;
	MAC(0xAFC) = 0x1E8480;
	MAC(0xA90) = 0x100C01;
	MAC(0xB90) = 0x100C01;
	MAC(0x1C98) = 0x100C01;
	MAC(0x1D98) = 0x100C01;
	MAC(0x544) |= 0x20000000;
	irq_restore();
	return i;
}

/* 0x135B2: clear the reorder buffer of hardware slot k (63 entries + 3 words) */
void ba_clear(u32 k)
{
	u32 i;

	irq_save();
	if (k < 4) {
		for (i = 64 * k; i < 64 * k + 63; i++)
			ba_tbl_wr(i, 0, 0);
		ba_tbl_wr(0x108 + k, 0, 0);
		ba_tbl_wr(0x118 + 2 * k, 0, 0);
		ba_tbl_wr(0x119 + 2 * k, 0, 0);
	}
	irq_restore();
}

/* 0x14956: Block-Ack engine reset (boot / BSS restart).  st is unused. */
u32 ba_init(u32 st)
{
	u32 i;

	(void)st;
	for (i = 0; i < 4; i++) {
		ROM_MEMCLR(BA_ENT(i), 1336);
		REG8(BA_ENT(i) + 0x525) = 0;
		REG8(BA_ENT(i) + 0x52A) = 0;
	}
	irq_save();
	for (i = 0; i < 320; i++)
		ba_tbl_wr(i, 0, 0);
	irq_restore();
	MAC(0xBC4) = 0;
	MAC(0xAC0) = 0x30B000;
	MAC(0xAC8) = 0xC00BA72C;
	MAC(0xACC) = 0x32100000;
	MAC(0xAF0) |= 0xC000;
	REG32(0x1EC44) = MAC(0xA50);
	i = MAC(0xB50);
	REG32(0x1EC60) = i;
	return i;			/* stock leaves it in r0 */
}

/* 0xF0A0: reorder table write (index, two words) with read-back, 10 tries;
 * stock passes the remaining try count to its delay (0x16C34) */
u32 ba_tbl_wr(u32 idx, u32 a, u32 b)
{
	u32 n;

	MAC(0xAE8) = idx;
	MAC(0xAE4) = b;
	MAC(0xAE0) = a;
	for (n = 10; n; n--) {
		delay1k();
		if (MAC(0xAE0) == a && MAC(0xAE4) == b)
			return 1;
	}
	return 0;
}

/* 0x16488: open hardware queue i for a BA stream: tid map word (0x19834),
 * enable bits, threshold v via mac_e30_set (stock passes its r1 through),
 * slot busy */
void ba_qmap(u32 i, u32 v, u32 tid)
{
	u32 m = REG32(0x19834 + 4 * tid);

	MAC(0xE00) |= 1u << (i + 8);
	MAC(0xEC0 + 4 * i) |= m;
	MAC(0xEE0) |= 0x1000;
	mac_e30_set(i, v);
	REG32(BA_CTRL + 20 * i + 12) = 1;
}

/* 0x16526: queue i aggregation enable; regfile 60 low nibble cleared */
void ba_qen(u32 i)
{
	MAC(0xE50) |= (i < 32 ? 1u << i : 0) | 0x80000000u;
	MAC(0xE54) = 1;
	MAC(0x240) = 0;
	MAC(0x244) = 0;
	rf_wr(60, rf_rd(60) & 0xF0);
}

u32 ba_seq_get(u32 e, u32 t)
{
	return H(e + 2 * t + 144);
}

u32 ba_seq_inc(u32 e, u32 t)
{
	u32 a = e + 2 * t + 144;

	H(a) = (H(a) + 1) & 0xFFF;
	return a;
}

u32 ba_tbl_rd(u32 i, volatile u32 *pa, volatile u32 *pb)
{
	MAC(0xAE8) = i;
	*pa = MAC(0xAE0);
	*pb = MAC(0xAE4);
	return 1;
}
