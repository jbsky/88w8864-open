/* mac_reg.c - 88W8864 MAC/host-interface register helpers, open-source.
 * Small accessors used by the host command dispatcher and the MAC code
 * (stock address in each comment); they replace the stock bodies through
 * entry redirects.
 *   mac_254_set_wait(bit)  stock 0x103F8  set MAC 0x254 bit, wait for its ack in
 *                                         0x258 (0x7A120 ticks max); returns 0x258
 *   mac_254_clr(bit)      stock 0x10424 MAC 0x254 bit clear
 *   mac_ofs_sync(q)        stock 0x10434  MAC 0xA040 + 8 q = 0xA044 + 8 q
 *   mac_tbl_find(mac)      stock 0x10044  index of mac in the 32-entry column-major
 *                                         table 0xC00B8004 (0 if absent)
 *   mac_a2e4(a, v)    stock 0xFE26  MAC 0xA2E4 = v
 *   mac_e80_b2(on)      stock 0xF3F2   MAC 0xE80 bit 2
 *   mac_514_bits(m, on) stock 0x103E2  MAC 0x514 |= m / &= ~m
 *   mac_c14_magic()     stock 0x124C2  0x80000C14 = one of two magic words (0x18B88)
 */
#include "os.h"

u32 hif_two(void)			/* 0x124D8 */
{
	return 2;
}

u32 hif_c10_get(void)			/* 0x124B2 */
{
	return REG32(0x80000C10);
}

void hif_c2c_set(u32 v)			/* 0x124BA */
{
	REG32(0x80000C2C) = v;
}

void mq_reset(void)			/* 0x808E: free-list head = pool base */
{
	REG32(0x18D5C) = REG32(0x201F8);
}

u32 mq_pop(u32 *out)			/* 0x8098: take a buffer from the free list */
{
	u32 h = REG32(0x18D5C);

	if (!h)
		return 0;
	*out = h + 0x10;
	REG32(0x18D5C) = REG32(REG32(0x18D5C));
	return 1;
}

void dpd_tbl_init(void)			/* 0xEECC */
{
	u32 i;

	REG32(0x19020) = 0;
	for (i = 0; i < 16; i++)
		*(volatile u16 *)(0x19024 + 2 * i) = 0x1E;
}

void mac_a0_set(u32 i, u32 v)		/* 0xFBF6 */
{
	MAC(0xA0 + 8 * i) = v;
}

void mac_a4_set(u32 i, u32 v)		/* 0xFC0E */
{
	MAC(0xA4 + 8 * i) = v;
}

void mac_260_set(u32 i, u32 v)		/* 0xFC26 */
{
	MAC(0x260 + 4 * i) = v;
}

void mac_e30_set(u32 i, u32 v)		/* 0x1643E: i >= 4, value capped */
{
	if (i <= 3)
		return;
	if (v > 0xFFFFC)
		v = 0xFFFFC;
	MAC(0xE30 + 4 * i) = v;
}

u32 mac_radio_en(u32 on)		/* 0xF418: MAC+0x300 bit 3; returns the new value */
{
	u32 v = MAC(0x300);

	v = on ? v | 8 : v & ~8u;
	MAC(0x300) = v;
	return v;
}

void mac_300_b2(u32 on)			/* 0xF78C: MAC+0x300 bit 2 */
{
	if (on)
		MAC(0x300) |= 4;
	else
		MAC(0x300) &= ~4u;
}

void mac_2d4_b1(u32 v)			/* 0xFDA4: bit 1 cleared when v == 1 */
{
	if (v == 1)
		MAC(0x2D4) &= ~2u;
	else
		MAC(0x2D4) |= 2;
}

void mac_644_set(u32 on)		/* 0xFD88: 0 clears the register */
{
	MAC(0x644) = on ? MAC(0x644) | 1 : 0;
}

u32 mac_380_count(void)			/* 0x10028: set bits of MAC+0x380 */
{
	u32 v = MAC(0x380), i, n = 0;

	for (i = 0; i < 32; i++)
		if ((v >> i) & 1)
			n++;
	return n;
}

u32 mac_254_set_wait(u32 bit)
{
	u32 m = 1u << bit, t0, v;

	MAC(0x254) |= m;
	t0 = REG32(CLOCK_US);
	do {
		v = MAC(0x258);
		if (REG32(CLOCK_US) - t0 > 0x7A120)
			break;
	} while (!(m & v));
	return v;
}

void mac_254_clr(u32 bit)
{
	MAC(0x254) &= ~(1u << bit);
}

void mac_ofs_sync(u32 q)
{
	MAC(0x40 + 8 * q) = MAC(0x44 + 8 * q);
}

u32 mac_tbl_find(const volatile u8 *mac)
{
	u32 i, j;

	for (i = 0; i < 32; i++) {
		for (j = 0; j < 6; j++)
			if (mac[j] != REG8(0xC00B8004 + i + 32 * j))
				break;
		if (j == 6)
			return i;
	}
	return 0;
}

void mac_a2e4(u32 a, u32 v)
{
	(void)a;
	MAC(0x2E4) = v;
}

void mac_e80_b2(u32 on)
{
	if (on)
		MAC(0xE80) |= 4;
	else
		MAC(0xE80) &= ~4u;
}

void mac_514_bits(u32 m, u32 on)
{
	if (on)
		MAC(0x514) |= m;
	else
		MAC(0x514) &= ~m;
}

void mac_c14_magic(void)
{
	REG32(0x80000C14) = REG32(SOFTAP_MODE) ? 0xF1F2F4A5 : 0xF0F1F2F4;
}
