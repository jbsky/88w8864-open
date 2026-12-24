/* sqinit.c - small SQRAM tables built at boot instead of being copied from
 * os/data/sqram_init.txt (data1d-j); os_boot calls sqram_tables_build after the copy.
 *
 *   0xC00030E8  u16[14]  802.11 legacy rate codes (500 kb/s units) in the host rate index order
 *                        (as LEG_KBPS, ratetab.c); bss.c looks a basic rate up there
 *   0xC0003148  u32[8]   ~(0xF << 4k): clears BSS k's nibble of MAC 0xA2F0 (dtim.c)
 *   0xC00031D8  u8[32]   BSS id -> hardware BSS slot, identity at start (bss.c, hostcmd.c)
 *   0xC0004DC8  u8[8]    BA stream -> hardware reorder slot, (i + 4) & 7 (ba.c)
 */
#include "os.h"

#define LEG_CODES	((volatile u16 *)0xC00030E8)
#define NIBBLE_CLR	((volatile u32 *)0xC0003148)
#define BSS_SLOT	((volatile u8 *)BSS_SLOTS)
#define BA_MAP		((volatile u8 *)0xC0004DC8)

static u32 leg_code(u32 i)		/* as ratetab.c */
{
	switch (i) {
	case 0: return 2;
	case 1: return 4;
	case 2: return 11;
	case 3: return 22;
	case 4: return 44;
	case 5: return 12;
	case 6: return 18;
	case 7: return 24;
	case 8: return 36;
	case 9: return 48;
	case 10: return 72;
	case 11: return 96;
	case 12: return 108;
	default: return 144;
	}
}

void sqram_tables_build(void)
{
	u32 i;

	for (i = 0; i < 14; i++)
		LEG_CODES[i] = leg_code(i);
	for (i = 0; i < 8; i++) {
		NIBBLE_CLR[i] = ~(0xFu << (4 * i));
		BA_MAP[i] = (i + 4) & 7;
	}
	for (i = 0; i < 32; i++)
		BSS_SLOT[i] = i;
}
