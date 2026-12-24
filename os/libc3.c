/* libc3.c - ARM EABI C library helpers, open-source (stock: ARM state).
 *   os_aeabi_memcpy(d, s, n)   stock 0x18190  (and 0x1826C, the word-aligned entry)
 *   os_aeabi_memset(d, n, c)   stock 0x18218
 *   os_aeabi_memclr(d, n)      stock 0x1822C
 *   os_uldivmod_c(n, d, out)   body of the 64-bit division (stock 0x182E8):
 *                              quotient / remainder, d = 0 gives 0 / n as stock
 * No return values: the stock routines leave residue in r0 that callers ignore
 * (EABI void).  Word copies when both pointers are aligned.
 */
#include "os.h"

void os_aeabi_memcpy(void *d, const void *s, u32 n)
{
	u8 *dp = d;
	const u8 *sp = s;

	if (!(((u32)dp | (u32)sp) & 3))
		for (; n >= 4; n -= 4, dp += 4, sp += 4)
			*(u32 *)dp = *(const u32 *)sp;
	while (n--)
		*dp++ = *sp++;
}

void os_aeabi_memset(void *d, u32 n, u32 c)
{
	u8 *dp = d;
	u32 w = (c & 0xFF) * 0x01010101u;

	while (n && ((u32)dp & 3)) {
		*dp++ = c;
		n--;
	}
	for (; n >= 4; n -= 4, dp += 4)
		*(u32 *)dp = w;
	while (n--)
		*dp++ = c;
}

void os_aeabi_memclr(void *d, u32 n)
{
	os_aeabi_memset(d, n, 0);
}

void os_uldivmod_c(u32 nl, u32 nh, u32 dl, u32 dh, u32 *out)
{
	unsigned long long n = ((unsigned long long)nh << 32) | nl;
	unsigned long long d = ((unsigned long long)dh << 32) | dl, q = 0, r = 0;
	int i;

	if (!d) {
		r = n;
	} else {
		for (i = 63; i >= 0; i--) {
			r = (r << 1) | ((n >> i) & 1);
			if (r >= d) {
				r -= d;
				q |= 1ull << i;
			}
		}
	}
	out[0] = q;
	out[1] = q >> 32;
	out[2] = r;
	out[3] = r >> 32;
}
