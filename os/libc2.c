/* libc2.c - C library, open-source.
 *   os_memcmp(a, b, n)    stock 0x18118  0 if equal, else a value with the sign
 *                                        of the first differing (unsigned) bytes.
 * As the stock: word-aligned blocks are compared a word at a time, and a word
 * mismatch returns the difference of the low 8 / 16 / 24 / 32 bits that first
 * differ (not of the single byte), so callers see the same value.
 */
#include "os.h"

s32 os_memcmp(const volatile u8 *a, const volatile u8 *b, u32 n)
{
	if (!(((u32)a | (u32)b) & 3)) {
		for (; n >= 4; n -= 4, a += 4, b += 4) {
			u32 x = *(const volatile u32 *)a, y = *(const volatile u32 *)b, s;

			if (x == y)
				continue;
			for (s = 24; s; s -= 8)
				if ((x << s) >> s != (y << s) >> s)
					return (s32)(((x << s) >> s) - ((y << s) >> s));
			return (s32)((x >> 24) - (y >> 24));
		}
	}
	for (; n; n--, a++, b++)
		if (*a != *b)
			return (s32)*a - (s32)*b;
	return 0;
}
