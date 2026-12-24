/* txdesc.c - TX descriptor post to the host DMA engine, open-source.
 *   tx_desc_post(fr, q, n, flag, a5, a6)   stock 0x12E42  count the frame (per
 *        type/subtype at 0x200C8, unicast at 0xC0004DC4), fill the next of 256
 *        28-byte descriptors at SQRAM 0xC00B8500 (queue code 64 + 8 q, or 40 for
 *        q 12; mailbox error 14 otherwise), barrier, kick 0x9000A160.
 *        Returns 0x80000001 (what the stock leaves in r0).
 *   hwc_ccmp_rx_dma(h, a, t, n, a5)           stock 0x12F90  CCMP decryption of h to a through one
 *        descriptor of the DMA engine; waits for the end
 */
#include "os.h"

u32 tx_desc_post(volatile u8 *fr, s32 q, u32 n, u32 flag, u32 a5, u32 a6)
{
	u32 h, fc, mc, r4, r5 = 0, r7, r8, r9, mgmt = 0, k, d;

	if (n)
		n--;
	r4 = n & 0xFFFF;
	r7 = *(volatile u16 *)(fr + 32) & 0xF;
	h = *(volatile u32 *)(fr + 4);
	mc = REG8(h + 6) & 1;
	REG32(RX_COUNTERS + 116) += 1;
	fc = *(volatile u16 *)(h + 2);
	if (!(fc & 12)) {
		r7 = 16;
		mgmt = 1;
		REG32(RX_COUNTERS + 120 + 4 * ((fc >> 4) & 0xF)) += 1;
	} else {
		REG32(RX_COUNTERS + 180 + 4 * ((fc >> 4) & 0xF)) += 1;
	}
	if (!mc)
		REG32(0xC0004DC4) += 1;
	if (flag)
		r8 = 0, r9 = 3;
	else
		r8 = 8, r9 = 0;
	if (r4 >= 64)
		r4 = 0;
	if (q < 8)
		r5 = 64 + 8 * q;
	else if (q == 12)
		r5 = 40;
	else
		mbox_wait(14);
	k = REG32(0x191F0 + 20);
	REG32(0x191F0 + 20) = k + 1;
	d = 0xC00B8500 + 28 * (k & 0xFF);
	REG32(d) = r8 | (r9 << 24) | 0x74010000;
	REG32(d + 4) = *(volatile u32 *)(fr + 4);
	REG32(d + 8) = 0;
	if (mc)
		r4 = a6 + 64;
	REG32(d + 12) = flag ? (r8 | (r5 << 24) | r4) : (r4 | (r5 << 24) | 0x80000);
	REG32(d + 16) = a5;
	REG32(d + 20) = (mgmt ? 0x47FF : 0xC78F) | (r7 << 16);
	REG32(d + 24) = r7 | 0xF5900;
	os_dsb();
	REG32(0x9000A160) = 0x80000001;
	return 0x80000001;
}

/* stock 0x12F90: synchronous single-descriptor send (SQRAM 0xC00BA100, kick
 * 0x9000A164), wait for its completion bit 17 in 0x9000A020, ack it; status
 * byte != 0 counts an error at 0xC0004DC0 and returns 1 */
u32 hwc_ccmp_rx_dma(volatile u8 *h, u32 a, u32 t, u32 n, u32 a5)
{
	u32 d = 0xC00BA100, mgmt = 0, r4, v;

	if (n)
		n--;
	r4 = n & 0xFFFF;
	if (!(*(volatile u16 *)(h + 2) & 12)) {
		mgmt = 1;
		t = 16;
	}
	*(volatile u16 *)h = *(volatile u16 *)h - 32;
	REG32(d) = 0x64030008;
	REG32(d + 4) = (u32)h;
	REG32(d + 8) = a;
	if (h[6] & 1)
		r4 = a5 + 64;
	REG32(d + 12) = r4;
	REG32(d + 16) = 0;
	REG32(d + 20) = (mgmt ? 0x47FF : 0xC78F) | (t << 16);
	REG32(d + 24) = t | 0xF5900;
	REG32(0x9000A020) = 0;
	os_dsb();
	REG32(0x9000A164) = 0x80000001;
	do
		v = REG32(0x9000A020);
	while (!(v & 0x20000));
	REG32(0x9000A020) = v & ~0x20000u;
	if (!(v & 0xFF))
		return 0;
	REG32(0xC0004DC0) += 1;
	return 1;
}
