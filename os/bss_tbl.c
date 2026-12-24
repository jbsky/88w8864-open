/* bss_tbl.c - runtime leaves, open-source.
 *   bss_tbl_init()       stock 0x903C  16 BSS records at SQRAM 0xC00B1818 (319 B
 *                                      each): MAC from 0x1E776, beacon interval
 *                                      100, default supported / extended rates
 *   ie_c4_build(i, buf)  stock 0x888A  element 0xC4 from the two sub-elements at
 *                                      SQRAM 0xC00030D5 / 0xC00030E0, if BSS i is
 *                                      up with a channel width code 16..28;
 *                                      returns the bytes written (0 if none)
 */
#include "os.h"

static void st16u(u32 a, u32 v)		/* unaligned halfword store, as stock */
{
	__asm__ volatile("strh %0, [%1]" : : "r"(v), "r"(a) : "memory");
}

void bss_tbl_init(void)
{
	static const u8 sr[4] = { 12, 24, 48, 0 };
	static const u8 xr[9] = { 12, 18, 24, 36, 48, 72, 96, 108, 0 };
	u32 i, k;

	for (i = 0; i < 16; i++) {
		volatile u8 *e = (volatile u8 *)(BSS_TABLE + 319 * i);

		e[38] = 1;
		st16u((u32)e + 39, 100);
		e[41] = 1;
		e[6] = 0;
		os_memcpy((void *)e, (const void *)OWN_MAC, 6);
		for (k = 0; k < 4; k++)
			e[61 + k] = sr[k];
		for (k = 0; k < 9; k++)
			e[75 + k] = xr[k];
	}
}

u32 ie_c4_build(u32 i, volatile u8 *buf)
{
	const volatile u8 *a = (const volatile u8 *)0xC00030D5, *b = (const volatile u8 *)0xC00030E0;
	u32 n, len, l;
	volatile u8 *p;

	if (REG32(0xC00ACF64 + 4 * i) != 1)
		return 0;
	if ((u32)(REG8(BSS_APMODE + i) - 16) > 12)
		return 0;
	if (!b[1] && !a[1])
		return 0;
	buf[0] = 0xC4;
	buf[1] = 0;
	n = 2;
	len = 0;
	p = buf + 2;
	if ((l = a[1])) {
		os_memcpy((void *)p, (const void *)a, l + 2);
		p += l + 2;
		n = l + 4;
		len = l + 2;
	}
	if ((l = b[1])) {
		os_memcpy((void *)p, (const void *)b, l + 2);
		n = (n + 2 + l) & 0xFFFF;
		len += l + 2;
	}
	buf[1] = len;
	return n;
}
