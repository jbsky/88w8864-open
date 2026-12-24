/* mac_defaults.c - MAC defaults, open-source.
 *   ac_blk_clr(e)      stock 0xB1E4   clear 36 bytes at e + 52, word +92
 *   mac_a510_def()     stock 0xF40C   MAC 0xA510 / 0xA540 defaults
 *   mac_a800_4()       stock 0xF3EA   MAC 0xA800 = 4
 *   tbtt_slot(i, x)    stock 0xFC32   MAC 0xA680 + 4 i = x * MAC 0xA670 + MAC 0xA674
 */
#include "os.h"

u32 ac_blk_clr(u32 e)
{
	ROM_MEMCLR(e + 52, 36);
	REG32(e + 92) = 0;
	return 1;
}

void mac_a510_def(void)
{
	MAC(0x510) = 0x7BDF8703;
	MAC(0x540) = 0x3FFFFF3D;
}

void mac_a800_4(void)
{
	MAC(0x800) = 4;
}

void tbtt_slot(u32 i, u32 x)
{
	MAC(0x680 + 4 * i) = x * MAC(0x670) + MAC(0x674);
}
