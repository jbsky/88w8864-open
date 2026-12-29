/* boot.c - initialised / zero-initialised data (vectors.S calls main afterwards).  Open-source replacement of
 * the stock armlink scatter-load (__main 0x40, table 0x186C0, copy 0xE4, LZ77 0x84, zero 0x10C).
 *
 * The five operations of the stock table, in its order (the two loads read the area the
 * third one clears):
 *   1. 0x1AD14 -> 0xC0002000, 0xC bytes, copy
 *   2. 0x1AD20 -> 0xC0003000, 0x1F2C bytes, LZ77 (RF calibration table at 0xC00031FC)
 *   3. 0x1AD14, 0x14F1C bytes: DTCM zero-initialised data
 *   4. 0xC000200C, 0x584 bytes: zero
 *   5. 0xC0004F2C, 0xB5ED0 bytes: zero (also clears whatever step 2 wrote past its end)
 * Runs on the final SVC stack (vectors.S); uses no initialised data of its own.
 *
 * OS_SQINIT_RAW (data1b): operation 2 copies os/data/sqram_init.txt, which the image builder
 * stores raw at SQINIT_SRC; operation 1 copied 0xC zero bytes and joins operation 4.
 */
#include "os.h"

static void copy(u8 *dst, const u8 *src, u32 n)
{
	while (n--)
		*dst++ = *src++;
}

static void zero(u32 *dst, u32 n)		/* n: multiple of 4 */
{
	for (n >>= 2; n; n--)
		*dst++ = 0;
}


#define SQINIT_SRC	0x39000		/* os/data/sqram_init.txt, placed raw by the image builder */

extern u32 os_bss[], os_bss_end[];	/* from the linker */

void os_boot(void)
{
	copy((u8 *)0xC0003000, (const u8 *)SQINIT_SRC, 0x1F2C);
	zero((u32 *)0x1AD14, 0x14F1C);
	zero((u32 *)HOST_CMD, 0x590);		/* the stock copied 0xC zero bytes, then zeroed the rest */
	zero((u32 *)0xC0004F2C, 0xB5ED0);
	zero(os_bss, (u32)os_bss_end - (u32)os_bss);	/* our own variables: nothing else clears them */
	sqram_tables_build();		/* sqinit.c: small SQRAM tables */
	globals_init();			/* ginit.c: initial values of the globals */
	rate_tables_build();		/* ratetab.c: tables of the in-place data built from 802.11 */
}
