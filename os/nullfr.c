/* nullfr.c - null-data frame, open-source.
 *   null_send(da, sa, a2, tid, qos, eosp, e)   stock 0x5242  allocate a frame from
 *        the pool at 0x18B64 + 108, build a (QoS) null-data frame to da from sa
 *        (FromDS), rate descriptor, submit it on queue 0 (freed on failure).
 */
#include "os.h"

u32 null_send(const volatile u16 *da, const volatile u16 *sa, u32 a2, u32 tid,
	      u32 qos, u32 eosp, volatile u8 *e)
{
	u32 p = buf_alloc(REG32(TX_POOL_SMALL)), h, v;

	if (!p)
		return 0;
	ROM_MEMCLR(p, 120);
	h = p + 116;
	REG32(p + 4) = h;
	v = (H(h + 2) | 0x200) & 0xFFFF;
	v = ((v & ~12u) + 8) & 0xFFFF;
	v = (v & ~0xF0u) + 64;
	H(h + 2) = v;
	H(h + 24) = 0;
	REG8(p) = 1;
	H(h) = 4;
	H(h + 6) = sa[0];
	H(h + 8) = sa[1];
	H(h + 10) = sa[2];
	H(h + 12) = da[0];
	H(h + 14) = da[1];
	H(h + 16) = da[2];
	H(h + 18) = da[0];
	H(h + 20) = da[1];
	H(h + 22) = da[2];
	fr_rate_desc((volatile u32 *)p);
	if (qos) {
		H(p + 32) = (H(p + 32) & ~0xFu) | (tid & 0xF);
		H(REG32(p + 4) + 2) |= 0x80;
		v = H(p + 32);
		if (eosp) {
			H(p + 32) = v | 16;
			H(REG32(p + 4) + 2) &= ~0x2000u;
		} else {
			H(p + 32) = v & ~16u;
			H(REG32(p + 4) + 2) |= 0x2000;
		}
		H(REG32(p + 4) + 24) = 0;
	}
	REG32(p + 28) |= 0x2000;
	H(p + 88) = 0;
	if (!tx_hw_submit((volatile u8 *)p, 0, a2, 1, e[143])) {
		REG8(p + 94) = 0;
		H(p + 88) = 10;
		buf_free(p);
	}
	return 0;
}
