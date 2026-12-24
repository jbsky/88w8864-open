/* macmisc.c - 88W8864 small MAC helpers called from the open host command
 * code (stock 0xF764, 0xFC6C, 0xFD74, 0xFD80, 0xF4E8, 0x164D8, 0x13204,
 * 0x5162, 0xBAC), open-source.  Return values are stock's r0 even where
 * callers ignore them.
 */
#include "os.h"

typedef u32 (*fn0r)(void);
typedef u32 (*fn1r)(u32);
typedef u32 (*fn3r)(u32, u32, u32);

/* 0xF764: MAC address registers (0x530 = bytes 0-3, 0x534 = bytes 4-5 | 2-3) */
u32 mac_addr_set(u8 *mac)
{
	u32 t;
	u8 *b = (u8 *)&t;

	os_memcpy(&t, mac, 4);
	MAC(0x530) = t;
	b[0] = mac[4];
	b[1] = mac[5];
	MAC(0x534) = t;
	return 0x8000A530;
}

/* 0xFC6C: MAC+0x500 from mode 0 / 1 / 2 */
u32 mac_500_set(u32 m)
{
	if (m == 0)
		m = 1;
	else if (m == 1)
		m = 0;
	else if (m != 2)
		return m;
	MAC(0x500) = m;
	return m;
}

/* 0xFD74 */
u32 mac_600_set(u32 a, u32 b)
{
	REG32(CLOCK_US) = b;
	MAC(0x604) = a;
	MAC(0x640) = 1;
	return 1;
}

/* 0xFD80 */
u32 mac_640_set(u32 v)
{
	MAC(0x640) = v;
	return v;
}

/* 0xF4E8: MAC+0x46C / 0x470 (inverted masks), two settings */
u32 mac_46c_set(u32 on)
{
	u32 a = on ? 0x151115 : 0x141014, b = on ? 0x45157377 : 0x45155377;

	MAC(0x46C) = ~a;
	MAC(0x470) = ~b;
	return ~b;
}

/* 0x164D8: MAC+0xE00 bit (8 + i) off */
u32 mac_e00_clr(u32 i)
{
	MAC(0xE00) &= ~(1u << (i + 8));
	return i + 8;
}

/* 0x13204 */
u32 ant_update(u32 a, u32 b, u32 c)
{
	rt_tbl14_init();
	return 1;
}

/* 0x5162 */
u32 tbl_count(void)
{
	return pool_free_cnt(REG32(TX_POOL_LARGE));
}

/* 0xBAC: regfile 3 = 0xFF, then stock 0x5690 */
u32 rf_reset3(void)
{
	rf_wr(3, 0xFF);
	mac_soft_reset();
	return 0;	/* no caller reads it */
}

/* 0x10174: MAC address of BSS id from the BSS register block */
u32 bss_mac_get(u32 id, u8 *out)
{
	u32 i;

	for (i = 0; i < 6; i++)
		out[i] = REG8(0xC00B8004u + (id & 0xFF) + 32 * i);
	return 6;
}

/* 0x10262: own MAC (sel 0: MAC+0x528/0x52C) or BSS MAC (id via 0xC00031D8) */
u32 own_mac_get(u8 *out, u32 sel, u32 id)
{
	u32 t;

	if (sel)
		return bss_mac_get(REG8(BSS_SLOTS + id), out);
	t = MAC(0x528);
	os_memcpy(out, &t, 4);
	t = MAC(0x52C);
	out[4] = t;
	out[5] = t >> 8;
	return (t >> 8) & 0xFF;
}

/* 0xF7A6: second MAC address (MAC+0x528 bytes 0-3, +0x52C bytes 4-5 | 2-3) */
u32 mac2_set(u8 *mac)
{
	u32 t;
	u8 *b = (u8 *)&t;

	os_memcpy(&t, mac, 4);
	MAC(0x528) = t;
	b[0] = mac[4];
	b[1] = mac[5];
	MAC(0x52C) = t;
	return 0x8000A528;
}

/* 0xF71A: SSID s (32 bytes, NUL padded) into MAC+0x550 (length) /
 * +0x554..0x573; returns the last word as stock */
u32 ssid_set(u8 *s)
{
	u8 buf[32];
	u32 n, i, w = 0;

	if (!s) {
		MAC(0x550) = 0;
		return 0;
	}
	ROM_MEMCLR((u32)buf, 32);
	for (n = 0; n < 32 && s[n]; n++)
		buf[n] = s[n];
	MAC(0x550) = n;
	for (i = 0; i < 32; i += 4) {
		os_memcpy(&w, s + i, 4);
		MAC(0x554 + i) = w;
	}
	return w;
}

/* 0xF432: slot time st[0xD8] and the 8 per-queue backoff slots */
u32 slot_timing(u32 st)
{
	u32 i;

	MAC(0x670) = ST32(st, 0xD8);
	for (i = 0; i < 8; i++)
		MAC(0x680 + 4 * i) = MAC(0x674) + ST32(st, 96 + 16 * i) * ST32(st, 0xD8);
	return 1;
}

/* 0xED34: 16 u16 words to 0x19024, 0x19020 = 0 */
u32 tbl16_load(u16 *src)
{
	u32 i;

	for (i = 0; i < 16; i++)
		*(volatile u16 *)(0x19024 + 2 * i) = src[i];
	REG32(0x19020) = 0;
	return 0;
}

/* 0x1233C: host ring descriptor p: base 0xC0002540, 0xC0002004/8, 19 slots */
u32 hif_ring_init(u32 *p)
{
	u32 i;

	p[0] = HOST_RINGS;
	p[1] = 0xC0002004;
	p[2] = 0xC0002008;
	for (i = 1; i < 20; i++)
		p[i + 3] = HOST_RINGS + 4 * i;
	return (u32)p;
}

/* 0x1235E: n words from src to 0xC0002540 (first argument unused) */
u32 hif_copy(u32 unused, u32 n, u32 *src)
{
	u32 i;

	(void)unused;
	for (i = 0; i < n; i++)
		REG32(HOST_RINGS + 4 * i) = src[i];
	return i;
}

/* 0x10296: contention windows (MAC+0xA0..0xBC) and AIFS (0x680..0x68C) */
u32 mac_cw_init(void)
{
	MAC(0xA0) = 7;
	MAC(0xA4) = 31;
	MAC(0xA8) = 7;
	MAC(0xAC) = 31;
	MAC(0xB0) = 7;
	MAC(0xB4) = 31;
	MAC(0xB8) = 7;
	MAC(0xBC) = 31;
	MAC(0x680) = 36;
	MAC(0x684) = 36;
	MAC(0x688) = 36;
	MAC(0x68C) = 36;
	return 0x8000A0A0;
}

static int same9(u32 a, u32 b)		/* low 9 bits equal (stock: lsl #23 compare) */
{
	return (a << 23) == (b << 23);
}

/* 0x102C2: 1 when every hardware queue is empty (read == write index) */
u32 mac_q_idle(void)
{
	static const u16 r[12][2] = {
		{ 0x6C, 0x68 }, { 0xA70, 0xA74 }, { 0xA78, 0xA7C }, { 0xB70, 0xB74 },
		{ 0xB78, 0xB7C }, { 0x74, 0x70 }, { 0x14, 0x10 }, { 0x64, 0x60 },
		{ 0x5C, 0x58 }, { 0x54, 0x50 }, { 0x4C, 0x48 }, { 0x44, 0x40 } };
	u32 i, a, b;

	for (i = 0; i < 12; i++) {
		a = MAC(r[i][0]);
		b = MAC(r[i][1]);
		if (!same9(a, b))
			return 0;
	}
	return 1;
}

/* 0x1036C */
u32 mac_3set(u32 a, u32 b, u32 c)
{
	MAC(0) = a;
	MAC(4) = b;
	MAC(8) = c;
	return a;
}

/* 0xF1F8: SIFS / slot related timings, short (st[0x25]) or long preamble */
u32 mac_pre_timing(u32 st)
{
	if (REG8(st + 37)) {
		MAC(0x1C8) = (MAC(0x1C8) & ~0xFF00u) | 0x7E00;
		MAC(0x1CC) = (MAC(0x1CC) & ~0xFF00u) | 0x6F00;
		MAC(0x1D0) = (MAC(0x1D0) & ~0xFF00u) | 0x6800;
		MAC(0x1AC) = (MAC(0x1AC) & ~0xFFFFu) | 0xB0;
		return 0x8000A1AC;
	}
	MAC(0x1C8) = (MAC(0x1C8) & ~0xFF00u) | 0xDE00;
	MAC(0x1CC) = (MAC(0x1CC) & ~0xFF00u) | 0xCF00;
	MAC(0x1D0) = (MAC(0x1D0) & ~0xFF00u) | 0xC800;
	MAC(0x1A8) = (MAC(0x1A8) & ~0xFFFFu) | 0x160;
	MAC(0x1AC) = (MAC(0x1AC) & ~0xFFFFu) | 0x110;
	return 0x8000A1A8;
}
