/* probe_resp.c - beacon HT op-mode and probe response, open-source.
 *   ht_opmode_set(bss, x)   stock 0x8F46  when x changes: patch the HT operation
 *                           element of BSS bss's beacon block, re-arm its beacon,
 *                           kick MAC 0x514 bit 27, refresh the management rate
 *   probe_build(bss, buf)   stock 0x8C1E  probe response = the beacon builder's
 *                           frame moved to the start of buf; returns its length
 */
#include "os.h"

u32 ht_opmode_set(u32 bss, u32 x)
{
	u32 g = BSS_GLOBALS;

	if (REG32(g + 40) == x)
		return x;
	ie_ht_set_a((const volatile u8 *)(HOST_IES + (u32)((s32)(s16)bss * 351) + 3), x);
	REG32(BCN_PENDING + 4 * bss) = BSS_TABLE + 319 * bss;
	REG32(g + 40) = x;
	mac_514_bits(1u << 27, 1);
	return bss_mgmt_rate(bss);
}

u32 probe_build(u32 bss, volatile u8 *buf)
{
	u32 n;

	bcn_build(bss, (volatile u8 *)(BSS_TABLE + 319 * bss), buf);
	n = *(volatile u16 *)buf;
	os_memcpy((void *)buf, (const void *)(buf + 32), n);
	return n;
}
