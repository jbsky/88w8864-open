/* ie_find.c - search of an element, mailbox wait, open-source.
 *   ret_zero()         stock 0x12D98 0          nop_void() stock 0x12D9C
 *   mbox_wait(v)       stock 0x792C  post v at 0x18D40, wait until 0x18D44 clears
 *   tick_count3(div)   stock 0xAEDA  ROM divisions (as 0xAE92, other constants)
 *   ie_find(b, id)     stock 0x8EBA  element id in the frame body b (length from
 *                                    the current frame descriptor), 0 if absent
 */
#include "os.h"

u32 ret_zero(void)
{
	return 0;
}

void nop_void(void)
{
}

void mbox_wait(u32 v)
{
	REG32(0x18D40) = v;
	while (REG32(0x18D44))
		;
}

u32 tick_count3(u32 div)
{
	u32 a = up4(ROM_UDIV(0x3980B40, div)), b = ROM_UDIV(3200, a + 101);

	if (!b)
		b = 1;
	return ROM_UDIV(0x3827000, ROM_UDIV(16 * b + 45, b) + a + 85);
}

u32 ie_find(const volatile u8 *b, u32 id)
{
	s32 len = *(volatile u16 *)REG32(BSS_GLOBALS + 20);
	const volatile u8 *p = b;

	while ((s32)(p - b) < len) {
		if (p[0] == id)
			return (u32)p;
		p += p[1] + 2;
	}
	return 0;
}
