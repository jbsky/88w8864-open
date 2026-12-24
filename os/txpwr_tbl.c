/* txpwr_tbl.c - per-rate TX power table of a channel, open-source.
 *   pwr_tbl_fill(out, band, ch, mode, sel)   stock 0xEAFA
 * out[16] u16: board limits (2.4 GHz: T2 + 4*(ch-1), 5 GHz: the T1 entry
 * whose first byte is ch) capped by the global caps at T2-0x20, then fixed
 * channel quirks.  A 5 GHz channel absent from T1 makes the stock read
 * address 0 (kept as is).
 */
#include "os.h"

#define T2      0x19044u

static inline u32 rd8(u32 a)
{
	return *(volatile u8 *)a;
}

static inline u32 cap(u32 v, u32 l)
{
	return v > l ? l : v;
}

#define T1	(0x190A0u + 0xB8)	/* the stock reaches its three tables (0x190A0, 0x1912C, 0x19168) from here */

void pwr_tbl_fill(volatile u16 *out, u32 band, u32 ch, u32 mode, u32 sel)
{
	const volatile u16 *L = (const volatile u16 *)(T2 - 0x20);
	u32 p = 0, q = 0, i, m;

	for (i = 0; i < 16; i++)
		out[i] = 0;
	if (band == 1) {
		if (mode == 4) {
			for (i = 0; i < 16; i++)
				out[i] = ((const volatile u16 *)(T1 + 0x10))[i];
			return;
		}
		for (i = 0; i < 0x23; i++)
			if (rd8(T1 - 0xB8 + 4 * i) == ch) {
				p = T1 - 0xB8 + 4 * i;
				break;
			}
		if (mode == 1)
			for (i = 0; i < 0xB; i++) {
				u32 b = rd8(T1 - 0x2C + 4 * i);

				if (b == ch || b == ch - 4) {
					q = T1 - 0x2C + 4 * i;
					break;
				}
			}
	} else {
		p = T2 + 4 * ch - 4;
		if (mode == 1) {
			if (sel == 1)
				q = T2 + 0x38 + 4 * ch - 4;
			else if (sel == 0)
				q = T2 + 0x38 + 4 * ch - 0x14;
		}
	}
	if (!band)
		out[0] = cap(rd8(p), L[0]);
	out[1] = cap(rd8(p + 1), L[1]);
	out[4] = cap(rd8(p + 1), L[4]);
	out[8] = cap(rd8((q ? q : p) + 1), L[8]);
	out[2] = cap(rd8(p + 2), L[2]);
	out[5] = cap(rd8(p + 2), L[5]);
	out[9] = cap(rd8((q ? q : p) + 2), L[9]);
	out[3] = cap(rd8(p + 3), L[3]);
	out[6] = cap(rd8(p + 3), L[6]);
	out[10] = cap(rd8((q ? q : p) + 3), L[10]);
	m = band == 1 ? 0xB : 0xD;
	out[7] = cap(L[7], m);
	out[11] = cap(L[11], m);
	if (!band) {
		if (ch - 8 <= 3) {
			out[8] = 0xE;
			out[9] = 0xD;
			out[10] = 0xD;
		} else if (ch == 0xE) {
			out[7] = 0xC;
		}
	} else if (ch - 0x24 <= 0xC) {
		out[7] = 0xA;
		out[8] = 0xB;
		out[9] = 0xB;
		out[10] = 0xB;
		out[11] = 0xB;
	} else if (ch - 0x34 <= 0x71) {
		out[1] = 0x11;
	}
}

#define PWR_TBL         0x2DE38u                        /* current table, 16 u16 */
#define PWR_OVERRIDE    (*(volatile u32 *)0x19020)      /* host table loaded (0xED18) */
#define ST_DC           0xDC

/* stock 0xECB6: refresh the current table unless the host loaded one.
 * Returns what the stock leaves in r0. */
u32 pwr_tbl_get(u32 band, u32 ch, u32 mode, u32 sel)
{
	if (PWR_OVERRIDE)
		return band;
	pwr_tbl_fill((volatile u16 *)PWR_TBL, band, ch, mode, sel);
	return PWR_TBL;
}

/* stock 0xECD2: table for (band, ch, mode) into out - the host table when
 * it matches the current channel, else computed. */
void pwr_tbl_for(volatile u16 *out, u32 band, u32 ch, u32 mode, u32 sel)
{
	void *st = (void *)RADIO_STATE;
	u32 i;

	if (ST32(st, ST_DC) == ch && ST32(st, ST_BAND) == band && ST32(st, ST_WIDTH) == mode &&
	    PWR_OVERRIDE) {
		for (i = 0; i < 16; i++)
			out[i] = ((const volatile u16 *)PWR_TBL)[i];
		return;
	}
	pwr_tbl_fill(out, band, ch, mode, sel);
}
