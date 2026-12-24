/* tim.c - TIM bitmap and indirect MAC writes, open-source.
 *   tim_update(bss, aid, set)   stock 0x96A0  set / clear a station's bit in the
 *                               TIM partial virtual bitmap of BSS bss and rebuild
 *                               the TIM element (offset, length, bytes); aid 0 =
 *                               the multicast bit.  Kept as stock, including the
 *                               upper bound left unchanged when no byte is set.
 *   mac_ind_wr(a, b, d, n)      stock 0xF190  indirect MAC write through 0xC14 /
 *                               0xC18, read back and compared
 *   tim_update_if(b,a,s)  stock 0x97A2  TIM update when BSS b has power save on
 */
#include "os.h"

#define TIM_MAX         REG32(BSS_GLOBALS + 28)

void tim_update(u32 bss, u32 aid, u32 set)
{
	volatile u8 *tim, *bm;
	u32 v, lr;

	irq_save();
	lr = BSS_TABLE + 319 * bss;
	tim = (volatile u8 *)(0xC00B0818 + 256 * bss);
	if (!aid) {
		v = set == 1 ? tim[4] | 1 : tim[4] & 0xFE;
	} else {
		u32 bit = 1u << (aid & 7), byte = aid >> 3, off, hi, top, len, k;

		bm = (volatile u8 *)(0xC00AF868 + 251 * bss);
		if (set) {
			if (TIM_MAX < byte)
				TIM_MAX = byte;
			bm[byte] |= bit;
		} else {
			bm[byte] &= ~bit;
		}
		off = 0;
		hi = TIM_MAX;
		while (off <= hi && !bm[off] && !bm[off + 1])
			off += 2;
		top = hi;
		while (hi > off) {
			if (bm[hi]) {
				top = hi;
				break;
			}
			hi--;
		}
		TIM_MAX = top;
		len = hi > off ? hi - off + 4 : 4;
		tim[5] = 0;
		tim[1] = len;
		for (k = 0; k <= hi; k++)
			tim[5 + k] = bm[k + off];
		if ((hi == off || len == 4) && !tim[5])
			off = 0;
		v = (tim[4] & 1) | off;
	}
	tim[4] = v;
	REG32(BCN_PENDING + 4 * bss) = lr;
	mac_514_bits(0x8000000, 1);
	irq_restore();
}

/* indirect access port: [0] control (bit 31 busy, bit 17 write, [19:18] bank, address), [1..3] data */
#define IND_PORT	((volatile u32 *)0x8000AC14)

static __attribute__((noinline)) void ind_idle(void)
{
	while (IND_PORT[0] & 0x80000000u)
		;
}

u32 mac_ind_wr(u32 a, u32 b, const volatile u32 *d, u32 n)
{
	u32 rb[3], i;

	n &= 3;
	ind_idle();
	for (i = 0; i < n; i++)
		IND_PORT[1 + i] = d[i];
	IND_PORT[0] = 0x20000 | (b & 3) << 18 | a;
	ind_idle();
	mac_ind_rd(a, b & 3, rb, n);
	for (i = 0; i < n; i++)
		if (rb[i] != d[i])
			return 0;
	return 1;
}

void tim_update_if(u32 bss, u32 aid, u32 set)
{
	if (REG8(RADIO_STATE + 404 + bss) & 1)
		tim_update(bss, aid, set);
}
