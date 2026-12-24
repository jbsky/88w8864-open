/* bcnbuild.c - beacon / probe response frame builder, open-source.
 *   bcn_build(bss, cfg, buf)   stock 0x8A04  802.11 management header (fc 0x50,
 *                              addresses), fixed fields, then the elements: SSID,
 *                              rates, DS/CF params, TIM / country / ERP / RSN / HT /
 *                              extended rates / vendor (WMM, WPS) / per-BSS blocks.
 *                              buf u16 0 = body length; returns length + 28.
 * Element-copy helpers are the open ones (bss_tbl.c, bcn_ie.c, ie_find.c, name32_cpy).
 */
#include "os.h"

static void st16(u32 p, u32 v)
{
	__asm__ volatile("strh %0, [%1]" : : "r"(v), "r"(p) : "memory");
}

#define CP(d, s, n)     os_memcpy((void *)(d), (const void *)(s), (n))

u32 bcn_build(u32 bss, volatile u8 *cfg, volatile u8 *buf)
{
	u32 fc, p, e, len;

	st16((u32)buf + 4, 0);
	fc = ((ld16u((u32)buf + 2) & 0xFF00) + 0x50) & 0xFEFF;
	st16((u32)buf + 2, fc);
	st16((u32)buf + 2, 0x50);
	CP(buf + 6, 0xC00030DA, 6);
	CP(buf + 12, cfg, 6);
	CP(buf + 18, cfg, 6);
	st16((u32)buf + 40, ld16u((u32)cfg + 39));
	buf[42] = cfg[59];
	buf[43] = cfg[60];
	p = (u32)buf + 44;
	REG8(p) = 0;
	len = name32_cpy((volatile u8 *)(p + 2), cfg + 6) & 0xFF;
	REG8(p + 1) = len;
	p += 2 + len;
	REG8(p) = 1;
	CP(p, 0xC00B2C70, 10);
	p += 2 + REG8(0xC00B2C71);
	if (cfg[50] == 2) {
		CP(p, cfg + 50, 7);
		p += 7;
	} else if (cfg[50] == 3) {
		CP(p, cfg + 50, 3);
		p += 3;
	}
	p += ie_cp_country((void *)p);
	if (buf[43] & 1) {
		p += ie_cp_pwr_constraint((void *)p);
		p += ie_cp_csa(bss, (void *)p);
	}
	if (!REG32(CUR_BAND) && REG8(BSS_APMODE + bss) != 1)
		p += ie_2a_build((volatile u8 *)p);
	if (cfg[113] == 48) {
		buf[42] |= 16;
		CP(0xC00B5749, cfg + 113, REG8(0xC00B574A) + 2);
		p += ie_cp_rsn((void *)p);
	}
	e = HOST_IES + (u32)((s32)(s16)bss * 351);
	CP(p, e + 3, REG8(e));
	p += REG8(e);
	CP(p, e + 151, REG8(e + 1));
	p += REG8(e + 1);
	if ((buf[43] & 1) && (u32)(REG8(BSS_APMODE + bss) - 16) <= 12) {
		p += ie_cp_pwr_envelope((void *)p);
		p += ie_c4_build(bss, (volatile u8 *)p);
	}
	CP(p, e + 175, REG8(e + 2));
	p += REG8(e + 2);
	if (cfg[89] == 221) {
		buf[42] |= 16;
		CP(0xC00B5731, cfg + 89, 24);
		p += ie_cp_wpa((void *)p);
	}
	if (cfg[161] == 221) {
		CP(0xC00B42E7, cfg + 161, 26);
		CP(p, 0xC00B42E7, 26);
		p += 26;
	}
	len = ie_cp_wsc_probe(bss, (void *)p) + p - (u32)buf - 32;
	*(volatile u16 *)buf = len;
	return (len + 28) & 0xFFFF;
}
