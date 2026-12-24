/* dtim.c - per-BSS DTIM countdown, open-source.
 *   dtim_tick(base, wr)   stock 0xFC86  for the 8 BSSes from base (0 / 8) that
 *       beacon: on each beacon interval multiple (counter modulo 2^shift, ROM
 *       division remainder) count the DTIM period down; with wr, write the BSS
 *       index and count to MAC 0xA648 / 0xA610.  Returns the new tick count.
 *       (The stock ends with a branch to another function's pop: no tail call.)
 */
#include "os.h"

u32 dtim_tick(u32 base, u32 wr)
{
	u32 c = RADIO_STATE + 460 + 4 * (base ? 1 : 0), i;

	for (i = base; i < base + 8; i++) {
		u32 s = RADIO_STATE + i, per, m, n, v;

		if (!(REG8(s + 404) & 1))
			continue;
		per = REG8(s + 388);
		if (!per)
			continue;
		m = 1u << REG8(s + 420);
		n = REG32(c);
		if (n - m * ROM_UDIV(n, m))
			continue;
		v = REG8(s + 443);
		if (!v)
			v = per;
		REG8(s + 443) = v - 1;
		if (wr) {
			MAC(0x610 + 56) = i - base;
			MAC(0x610) = REG8(s + 443);
		}
	}
	REG32(c) += 1;
	return REG32(c);
}

/* stock 0x10518: beacon timer of BSS i: interval split into 4 / 8 / 16 slots by
 * the BSS count (0x191E8), TBTT period / pre-TBTT to MAC 0xA618 / 0xA640 /
 * 0xA634, then (BSSes up) the BSS's 4-bit DTIM nibble x in MAC 0xA2F0.
 * Returns the period rounded to the slot count. (Ends in another pop.) */
u32 bcn_timer_cfg(u32 i, u32 itv, u32 x)
{
	u32 n, div = 4, q, k;

	REG32(0x191EC) = 1;
	n = REG8(0x191E8);
	if (n > 8)
		div = 16;
	else if (n > 4)
		div = 8;
	q = ROM_UDIV(itv, div);
	MAC(0x618) = q;
	MAC(0x618 + 40) = 16;
	MAC(0x618 + 28) = (q << 10) - 2048;
	if (n) {
		MAC(0x614) = 0;
		MAC(0x640) = 8;
		k = i & 7;
		MAC(0x2F0) = (MAC(0x2F0) & REG32(0xC0003148 + 4 * k)) | ((x & 15) << (4 * k));
	}
	return q * div;
}

/* stock 0xFEE8: common beacon interval = the smallest of the beaconing BSSes
 * (cap 1000, at 0x1E90C), each BSS's interval as a power-of-two multiple of it
 * (shift at +420), its beacon timer, interval rounded to the slot period */
void bcn_intervals(void)
{
	u32 min = 1000, i;

	for (i = 0; i < 16; i++) {
		u32 bi = *(volatile u16 *)(BCN_INTERVALS + 2 * i);

		if (bi && (REG8(RADIO_STATE + 404 + i) & 1) && bi < min)
			min = bi;
	}
	*(volatile u16 *)BCN_INTERVAL_MIN = min & 0xFFFF;
	for (i = 0; i < 16; i++) {
		volatile u16 *p = (volatile u16 *)(BCN_INTERVALS + 2 * i);
		s32 q;
		u32 sh = 0, r;

		if (!*p || !(REG8(RADIO_STATE + 404 + i) & 1))
			continue;
		if (REG8(0x191E8) > 8)
			*p = min & 0xFFFF;
		q = ROM_UDIV(*p, *(volatile u16 *)BCN_INTERVAL_MIN);
		while (q > 1) {
			q = (q + (s32)((u32)q >> 31)) >> 1;
			sh++;
		}
		REG8(RADIO_STATE + 420 + i) = sh;
		r = bcn_timer_cfg(i, *(volatile u16 *)BCN_INTERVAL_MIN, sh);
		*p = ROM_UDIV(*p, r) * r;
	}
}
