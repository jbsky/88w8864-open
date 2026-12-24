/* crypto_hw.c - host DMA block cipher engine (0x9000A800..), open-source.
 *   hwc_wep_tx(buf, key, wide, kid)        stock 0x1293C
 *   hwc_wep_rx(buf, dst, key, wide)        stock 0x129B2  -> status & 4
 * buf: packet descriptor, u16 length at +0, IV bytes at +0x20, payload at
 * +0x24.  wide = 1: 4-word key, else 2 words.  The engine is polled with
 * the stock 30-iteration spin between status reads.
 *   hwc_tkip_key(k, src)    stock 0x12D9E  16-byte key (via a stack copy) to the
 *                                          host cipher engine 0x9000A800, IV words
 *                                          k[0], k[1] to +0x104 / +0x108
 */
#include "os.h"

#define HDMA            0x9000A000u
#define HR(o)           REG32(HDMA + (o))
#define HWC_PENDING     (*(volatile u32 *)(0x191F0 + 8))

static void spin(void)
{
	u32 i;

	for (i = 0; i < 0x1E; i++)
		__asm__ volatile("");
}

static void wait_idle(void)
{
	do
		spin();
	while (HR(0x934) & 1);
}

u32 hwc_wep_tx(volatile u8 *buf, const volatile u32 *key, u32 wide, u32 kid)
{
	u32 len;

	(void)HR(0x92C);
	HR(0x900) = 0;
	HR(0x918) = key[0];
	HR(0x91C) = key[1];
	if (wide == 1) {
		HR(0x920) = key[2];
		HR(0x924) = key[3];
	}
	buf[0x20] = ((const volatile u8 *)key)[0];
	buf[0x21] = ((const volatile u8 *)key)[1];
	buf[0x22] = ((const volatile u8 *)key)[2];
	buf[0x23] = kid << 6;
	len = *(volatile u16 *)buf - 8;
	HR(0x818) = 0;
	HR(0x838) = (u32)buf + 0x24;
	HR(0x840) = (u32)buf + 0x24;
	HR(0x83C) = len;
	HR(0x900) = (1 + (wide << 6)) | 4;
	wait_idle();
	HWC_PENDING = 0;
	return 0;
}

u32 hwc_wep_rx(volatile u8 *buf, u32 dst, volatile u8 *key, u32 wide)
{
	u32 len, cmd, st;

	while (HR(0x934) & 1)
		spin();
	len = *(volatile u16 *)buf - 0x24;
	(void)HR(0x92C);
	HR(0x900) = 0;
	key[0] = buf[0x20];
	key[1] = buf[0x21];
	key[2] = buf[0x22];
	HR(0x918) = ((volatile u32 *)key)[0];
	HR(0x91C) = ((volatile u32 *)key)[1];
	if (wide == 1) {
		HR(0x920) = ((volatile u32 *)key)[2];
		HR(0x924) = ((volatile u32 *)key)[3];
	}
	HR(0x838) = (u32)buf + 0x24;
	HR(0x840) = dst;
	HR(0x83C) = len;
	cmd = 1 + (wide << 6);
	if (!(((volatile u16 *)buf)[1] & 0x400))
		cmd |= 8;
	HR(0x900) = cmd;
	wait_idle();
	st = HR(0x934) & 4;
	if (st)
		(void)HR(0x92C);
	HR(0x950) = 1;
	return st;
}

/* 48-bit field of the 802.11 header: byte o | word (o + 1) << 8 */
static u32 hdr48(const volatile u8 *b, u32 o)
{
	u32 w = ld32u((u32)(b + o + 1));

	return b[o] | (w << 8);
}

/* stock 0x12A4C: TKIP: addresses and priority of the frame header for the Michael MIC, then encrypt.
 * pn = TKIP sequence counter (lo 32 in pn_lo, hi 16 in pn_hi), hl = header info,
 * kid = key index (5th argument). */
u32 hwc_tkip_tx(volatile u8 *buf, u32 pn_lo, u32 pn_hi, u32 hl, u32 kid)
{
	u32 len = *(volatile u16 *)buf - 0x14, f;

	HR(0x898) = 0;
	HR(0x89C) = 0;
	HR(0x8A0) = 0;
	HR(0x8A4) = 0;
	HR(0x8A8) = 0;
	HR(0x900) = 0;
	(void)HR(0x92C);
	(void)HR(0x928);
	(void)HR(0x930);
	HR(0x838) = (u32)buf + 0x28;
	HR(0x83C) = len;
	HR(0x840) = (u32)buf + 0x20;
	f = ((volatile u16 *)buf)[1];
	if (!(f & 0x100)) {
		HR(0x82C) = hdr48(buf, 0x12);
		HR(0x830) = *(volatile u16 *)(buf + 0x16);
		HR(0x824) = hdr48(buf, 6);
		HR(0x828) = *(volatile u16 *)(buf + 0xA);
	} else {
		if (!(f & 0x200)) {
			HR(0x82C) = hdr48(buf, 0xC);
			HR(0x830) = *(volatile u16 *)(buf + 0x10);
		} else {
			HR(0x82C) = hdr48(buf, 0x1A);
			HR(0x830) = *(volatile u16 *)(buf + 0x1E);
		}
		HR(0x824) = hdr48(buf, 0x12);
		HR(0x828) = *(volatile u16 *)(buf + 0x16);
	}
	HR(0x810) = hdr48(buf, 0xC);
	HR(0x814) = *(volatile u16 *)(buf + 0x10);
	HR(0x834) = hl;
	if (!(((volatile u16 *)buf)[1] & 0x400))
		HR(0x900) = 8;
	HR(0x81C) = pn_hi | (pn_lo << 16);
	HR(0x820) = pn_lo >> 16;
	HR(0x818) = 0x20 | (kid << 6);
	HR(0x900) |= 0x30047;
	wait_idle();
	*(volatile u32 *)(0x191F0 + 4) = 0;
	return 0;
}

/* TKIP reception of fragmented frames, 16 slots of 24 bytes: u16 sequence number, u8 last fragment, u8 used,
 * 5 words of the Michael state kept from one fragment to the next */
#define RXS             0x2DE90u
#define RXS_TAG(i)      (*(volatile u16 *)(RXS + 24 * (i)))
#define RXS_KID(i)      (*(volatile u8 *)(RXS + 24 * (i) + 2))
#define RXS_USED(i)     (*(volatile u8 *)(RXS + 24 * (i) + 3))
#define RXS_W(i, k)     (*(volatile u32 *)(RXS + 24 * (i) + 4 + 4 * (k)))

/* stock 0x12B62: TKIP receive - slot of the fragment, addresses for the MIC,
 * decrypt into dst.  Returns status & 0xE, 0x80 if no slot matches the fragment. */
u32 hwc_tkip_rx(volatile u8 *buf, u32 dst, u32 hl)
{
	u32 len = (*(volatile u16 *)buf - 0x28) & 0xFFFF;
	u32 f = ((volatile u16 *)buf)[1];
	u32 x = *(volatile u16 *)(buf + 0x18);
	u32 cmd = 0x20000, keyed = 0, kid = 0, s = 0, i, r4, st;

	if (!(f & 0x400) && !(x & 0xF)) {
		cmd = 0x30000;
		goto zero;
	}
	kid = x & 0xF;
	keyed = 1;
	if (!kid) {
		for (i = 0; i < 16; i++)
			if (!RXS_USED(i)) {
				RXS_USED(i) = 1;
				RXS_TAG(i) = x >> 4;
				s = i;
				RXS_KID(i) = kid;
				break;
			}
		if (i == 16) {
			u32 c = REG32(0x191F0 + 0x10);

			s = c & 0x10;
			RXS_TAG(s) = x >> 4;
			RXS_KID(s) = kid;
			REG32(0x191F0 + 0x10) = c + 1;
		}
		cmd |= 0x10000;
		goto zero;
	}
	for (i = 0; i < 16; i++)
		if (RXS_TAG(i) == x >> 4 && RXS_KID(i) == kid - 1) {
			s = i;
			RXS_KID(i) = kid;
			if (!(((volatile u16 *)buf)[1] & 0x400))
				RXS_USED(i) = 0;
			break;
		}
	if (i == 16)
		return 0x80;
	goto nonce;
zero:
	HR(0x898) = 0;
	HR(0x89C) = 0;
	HR(0x8A0) = 0;
	HR(0x8A4) = 0;
	HR(0x8A8) = 0;
nonce:
	if (!buf)
		return 0;
	HR(0x900) = 0;
	(void)HR(0x92C);
	(void)HR(0x928);
	(void)HR(0x930);
	HR(0x838) = (u32)buf + 0x20;
	/* 4-address QoS data (mesh): the header is 6 bytes longer than the
	 * engine assumes - start the payload past addr4 (stock meshuni hook
	 * 0x12C72 -> 0x30200) */
	if ((((volatile u16 *)buf)[1] & 0xC) == 8 &&
	    (((volatile u16 *)buf)[1] & 0x380) == 0x380) {
		len -= 6;
		HR(0x838) = (u32)buf + 0x26;
	}
	HR(0x83C) = len;
	HR(0x840) = dst;
	f = ((volatile u16 *)buf)[1];
	if (!(f & 0x200)) {
		HR(0x82C) = hdr48(buf, 0xC);
		HR(0x830) = *(volatile u16 *)(buf + 0x10);
		HR(0x824) = hdr48(buf, 0x12);
		r4 = *(volatile u16 *)(buf + 0x16);
	} else if (!(f & 0x100)) {
		HR(0x82C) = hdr48(buf, 0x12);
		HR(0x830) = *(volatile u16 *)(buf + 0x16);
		HR(0x824) = hdr48(buf, 6);
		r4 = *(volatile u16 *)(buf + 0xA);
	} else {
		HR(0x82C) = hdr48(buf, 0x1A);
		HR(0x830) = *(volatile u16 *)(buf + 0x1E);
		HR(0x824) = hdr48(buf, 0x12);
		r4 = *(volatile u16 *)(buf + 0x16);
	}
	HR(0x828) = r4;
	HR(0x810) = hdr48(buf, 0xC);
	HR(0x814) = *(volatile u16 *)(buf + 0x10);
	HR(0x834) = hl;
	if (!(((volatile u16 *)buf)[1] & 0x400))
		HR(0x900) = 8;
	if (keyed && kid) {
		HR(0x898) = RXS_W(s, 0);
		HR(0x89C) = RXS_W(s, 1);
		HR(0x8A0) = RXS_W(s, 2);
		HR(0x8A4) = RXS_W(s, 3);
		HR(0x8A8) = RXS_W(s, 4);
	}
	HR(0x900) |= cmd | 0x43;
	wait_idle();
	st = HR(0x934) & 0xE;
	if (!(((volatile u16 *)buf)[1] & 0x400))
		HR(0x950) = 1;
	if (keyed) {
		RXS_W(s, 0) = HR(0x890);
		RXS_W(s, 1) = HR(0x894);
		RXS_W(s, 2) = HR(0x8AC);
		RXS_W(s, 3) = HR(0x8B0);
		RXS_W(s, 4) = HR(0x8B4);
	}
	return st;
}

void hwc_tkip_key(const volatile u32 *k, const void *src)
{
	u32 t[4];

	os_memcpy(t, src, 16);
	REG32(0x9000A800) = t[0];
	REG32(0x9000A804) = t[1];
	REG32(0x9000A808) = t[2];
	REG32(0x9000A80C) = t[3];
	REG32(0x9000A904) = k[0];
	REG32(0x9000A908) = k[1];
	REG32(0x9000A900) = 0;
}
