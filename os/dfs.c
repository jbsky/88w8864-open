/* dfs.c - radar pulse classification (DFS), open-source.
 *   dfs_width_class(a, b, chirp, st)     stock 0x16830  pulse type code of a
 *                                        width pair, 0xFFFF if none
 *   dfs_pri_match(pri, w, n, tbl, cnt)   stock 0x16908  count the table
 *                                        patterns a pulse matches; 0 if any,
 *                                        else 0xFFFF
 * State at SQRAM 0xC0004DD0: byte 0 = PRI tolerance, +0x1C = regulatory
 * domain (1, 2, 3).  The 32-bit division is the boot ROM routine.
 */
#include "os.h"

u32 dfs_width_class(u32 a, u32 b, u32 chirp, void *st)
{
	u32 avg = (a + b) >> 1, dom, ch;
	u32 lo = 0xFF, hi = 0, code = 0xFFFF, div = 2, mul = 1, top = 0;
	u32 min = 0xFF, max = 0;

	if (!avg)
		avg = 1;
	if ((int)(a - b) > 2)
		return 0xFFFF;
	dom = REG32(DFS_STATE + 0x1C);
	if (dom == 1) {
		if (!chirp) {
			min = 1, max = 0x14, code = 0xFF00;
			goto window;
		}
		div = 5, mul = 4, lo = 0x32, top = 0x64, code = 0x105;
		goto ratio;
	}
	if (dom == 2) {
		if (!chirp) {
			min = 1, max = 0x1E, code = 0xFF00;
			goto window;
		}
		lo = 0x14, top = 0x1E, code = 0x205;
		goto ratio;
	}
	if (dom == 3) {
		ch = ST32(st, ST_CH);
		if (ch - 0x34 <= 0xC) {
			if (chirp)
				return 0xFFFF;
			min = 1, max = 1, code = 0xFF00;
			goto window;
		}
		if (ch - 0x64 <= 0x28) {
			if (!chirp) {
				min = 1, max = 0x14, code = 0xFF00;
				goto window;
			}
			div = 5, mul = 4, lo = 0x32, top = 0x64, code = 0x317;
			goto ratio;
		}
	}
	if (!chirp)
		goto window;
ratio:
	(void)hi;
	if ((int)(ROM_UDIV((u32)((s16)lo * (s16)mul), div) - 4) > (int)avg)
		return 0xFFFF;
	if (avg > top + 4)
		return 0xFFFF;
	return code;
window:
	if (avg < min || avg > max + 4)
		return 0xFFFF;
	return code;
}

u32 dfs_pri_match(u32 pri, u32 w, u32 n, const volatile u16 *tbl, volatile u8 *cnt)
{
	u32 tol = REG8(DFS_STATE), hit = 0, i;

	for (i = 0; i < n; i = (i + 1) & 0xFFFF) {
		const volatile u16 *e = tbl + 5 * i;
		u32 lo = e[0] - tol, q;

		if (!(lo <= pri && e[1] + tol >= pri) &&
		    !(lo <= pri >> 1 && e[1] + tol >= pri >> 1)) {
			q = ROM_UDIV(pri, 3);
			if (q < lo || q > e[1] + tol)
				continue;
		}
		if (((const volatile u8 *)e)[4] - 1 > w || ((const volatile u8 *)e)[5] + 1 < w)
			continue;
		hit = 1;
		cnt[i]++;
	}
	return hit ? 0 : 0xFFFF;
}
