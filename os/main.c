/* main.c - C entry of the firmware, open-source (stock main 0x5DE + its helper 0x3C0).
 *
 * Reached from the start-up code once the C environment is set up.  Prepares the
 * boot ROM kernel - its RAM 0x3FE6C-0x3FFFF cleared, then the four words it reads
 * there - and enters it (Thumb 0xFFFF4B68), which never returns:
 *   [0x3FEF4]  ARM hook run first: caches / MMU / mode stacks set-up (stock 0x188)
 *   [0x3FEF8]  application entry: fw_init (open, init.c; the ROM calls it with one argument)
 *   [0x3FEFC]  ARM IRQ hook the ROM IRQ handler jumps to (stock 0x3AC)
 *   [0x3FEA0]  0xF0F0F0F0, a fill pattern the kernel checks
 */
#include "os.h"

#define ROM_RAM		0x3FE6C
#define ROM_RAM_END	0x40000
#define ROM_KERNEL	0xFFFF4B69		/* Thumb */

#define OS_HOOK_CACHE	((u32)hook_cache_mmu)
#define OS_HOOK_IRQ	((u32)hook_irq)

int os_main(void)
{
	for (volatile u32 *p = (volatile u32 *)ROM_RAM; p < (volatile u32 *)ROM_RAM_END; p++)
		*p = 0;
	REG32(0x3FEF4) = OS_HOOK_CACHE;
	REG32(0x3FEF8) = (u32)fw_init;
	REG32(0x3FEFC) = OS_HOOK_IRQ;
	REG32(0x3FEA0) = 0xF0F0F0F0;
	((void (*)(void))ROM_KERNEL)();
	return 0;
}
