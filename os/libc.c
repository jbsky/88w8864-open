/* libc.c - minimal C library for the open-source firmware.
 *   os_memcpy(dst, src, n)   replaces the stock C library memcpy (0x18190, 0x1826C)
 *   os_dsb()          stock 0x428   data synchronisation barrier (ARM entry)
 *   os_memclr(p, n)          replaces the stock memclr (0x18228, 0x1822C, 0x18684) */
#include "os.h"

void *os_memcpy(void *dst, const void *src, u32 n)
{
	u8 *d = dst;
	const u8 *s = src;

	while (n--)
		*d++ = *s++;
	return dst;
}

void os_memclr(void *p, u32 n)
{
	u8 *d = p;

	while (n--)
		*d++ = 0;
}

void os_dsb(void)
{
	__asm__ volatile(".inst.w 0xf3bf8f4f" ::: "memory");	/* dsb sy */
}
