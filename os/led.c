/* led.c - LED block, open-source.
 *   led_init()          stock 0x1666E  LED/GPIO block 0xB0000A00 reset, state 0x18A9C = 1
 *   led_off()           stock 0x1669A  \
 *   led_mode2()         stock 0x166BC   > state transitions of that block
 *   led_mode1()         stock 0x166E2  /
 *   tick_count2(div)    stock 0xAE6C   ROM divisions (as 0xAE92, other constants)
 *   name32_cpy(d, s)    stock 0x89E4   copy a NUL-terminated name, at most 32 bytes
 */
#include "os.h"

#define LED             0xB0000A00u
#define LED_ST          REG8(0x18A9C)

u32 led_init(void)
{
	REG32(LED + 8) &= ~2u;
	LED_ST = 1;
	REG32(LED) &= ~12u;
	REG32(LED + 0x50) |= 16;
	*(volatile u16 *)(LED + 0x38) = 0;
	*(volatile u16 *)(LED + 0x28) = 0x40;
	return LED;
}

u32 led_off(void)
{
	if (!LED_ST)
		return 0;
	REG32(LED) &= ~12u;
	REG32(LED + 8) |= 2;
	LED_ST = 0;
	return 0;
}

u32 led_mode2(void)
{
	if (LED_ST == 2)
		return 2;
	*(volatile u16 *)LED = 4;
	REG32(LED + 8) &= ~2u;
	REG32(LED + 12) &= ~2u;
	LED_ST = 2;
	return 2;
}

u32 led_mode1(void)
{
	if (LED_ST == 1)
		return 1;
	REG32(LED) |= 12;
	REG32(LED + 8) &= ~2u;
	LED_ST = 1;
	return 1;
}

u32 tick_count2(u32 div)
{
	u32 a = ROM_UDIV(0xBB4180, div) + 0x1BE;

	return ROM_UDIV(0xB3B000, ROM_UDIV(0x1B580, div) + a + 0x6A);
}

u32 name32_cpy(volatile u8 *d, const volatile u8 *s)
{
	u32 i;

	for (i = 0; i < 32 && s[i]; i++)
		d[i] = s[i];
	if (i < 32)
		d[i] = 0;
	return i;
}
