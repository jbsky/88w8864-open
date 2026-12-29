/* ba_bar.c - BAR matching and popcount, open-source.
 *   popcount(x)      stock 0x4C8   number of set bits
 *   ba_bar_match(f)  stock 0x1371A a received BlockAckReq f: if it is not the
 *                    one already recorded at 0x306B0 + 0x9A0, find the TX BA
 *                    queue 0..3 of the same peer / TID / RA and store its
 *                    starting sequence and bitmap (8 bytes) there.  Returns f.
 *   (0x31050.. lies in the second appended area: never written by the stock,
 *    so the "already recorded" test compares against unrelated bytes, as it
 *    compared against zeros before - not a reachable match either way.)
 */
#include "os.h"

u32 popcount(u32 x)
{
	u32 n = 0;

	while (x) {
		n++;
		x &= x - 1;
	}
	return n;
}

static u32 same(const volatile u8 *f, u32 a, u32 ta, u32 tid, u32 ra)
{
	u32 k;

	for (k = 0; k < 6; k++)
		if (f[12 + k] != B(a + ta + k))
			return 0;
	if (B(a + tid) != (H(f + 32) >> 12))
		return 0;
	(void)ra;
	return 1;
}

u32 ba_bar_match(volatile u8 *f)
{
	u32 q7 = 0x306B0, i, k;

	if (same(f, q7, 0x9A0, 0x9A7, 0)) {
		for (k = 0; k < 6; k++)
			if (f[6 + k] != B(q7 + 0x9B5 + k))
				break;
		if (k == 6 && B(q7 + 0x9AD))
			return (u32)f;
	}
	for (i = 0; i < 4; i++) {
		u32 t = BA_STREAMS + 1336 * i;

		if (!same(f, t, 0x518, 0x51F, 0) || !B(t + 0x525))
			continue;
		for (k = 0; k < 6; k++)
			if (f[6 + k] != B(t + 0x52D + k))
				break;
		if (k < 6)
			continue;
		if (!softba_mine(i, H(f + 34) >> 4, f + 36))
			return (u32)f;
		B(t + 0x524) = 0;
		softba_ba(1, i);
		H(t + 0x528) = H(f + 34) >> 4;
		for (k = 0; k < 8; k++)
			B(t + 0x508 + k) = f[36 + k];
		return (u32)f;
	}
	return (u32)f;
}
