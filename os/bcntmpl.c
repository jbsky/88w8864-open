/* bcntmpl.c - the firmware beacon template, open-source.
 *   bcn_tmpl(bss, cfg)   stock 0x90F4  build BSS bss's beacon in its 648-byte
 *        beacon slot at SQRAM 0xC00ACFE8 + 648 bss (frame at +48): header
 *        (fc 0x80), beacon interval, SSID (zeroed when hidden), rates, DS,
 *        TIM (position kept at 0xC00B2C30 + 4 bss for the TIM updater), the
 *        same elements as the probe response, then the slot descriptor (rate,
 *        antenna, TIM offset) and, with several BSSes, the staggered TBTT
 *        offsets of all 16 slots.  This is the firmware beaconing; with
 *        OS_NO_FW_BEACON (feature step bcn2) the frame length is zeroed and
 *        only the mac80211 beacons go out.
 */
#include "os.h"

#define CP(d, s, n)     os_memcpy((void *)(d), (const void *)(s), (n))
#define TIMPOS(b)       REG32(0xC00B2C30 + 4 * (b))

static void body(u32 bss, volatile u8 *cfg, volatile u8 *f)
{
	u32 p, bi, n, tim, blk, len;

	H(f + 2) = 0x80;
	CP(f + 6, 0xC00030DA, 6);
	CP(f + 12, cfg, 6);
	CP(f + 18, cfg, 6);
	bi = H(BCN_INTERVALS + 2 * bss);
	if (!bi)
		bi = ld16u((u32)cfg + 39);
	H(f + 40) = bi;
	f[42] = cfg[59];
	f[43] = cfg[60];
	f[44] = 0;
	n = name32_cpy(f + 46, cfg + 6) & 0xFF;
	f[45] = n;
	if (!(H(RADIO_STATE + 438) & (1u << bss)))
		os_memclr((void *)(f + 46), n);
	p = (u32)f + 46 + f[45];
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
	TIMPOS(bss) = p;
	tim = 0xC00B0818 + 256 * bss;
	if (REG8(tim) != 5 || REG8(tim + 3) != cfg[41]) {
		REG8(tim) = 5;
		REG8(tim + 3) = cfg[41];
		REG8(tim + 4) = 0;
		REG8(tim + 5) = 0;
		REG8(tim + 1) = 4;
	}
	CP(p, tim, REG8(tim + 1) + 2);
	p += REG8(TIMPOS(bss) + 1) + 2;
	p += ie_cp_country((void *)p);
	if (f[43] & 1) {
		p += ie_cp_pwr_constraint((void *)p);
		p += ie_cp_csa(bss, (void *)p);
	}
	if (!W(CUR_BAND) && REG8(BSS_APMODE + bss) != 1)
		p += ie_2a_build((volatile u8 *)p);
	if (cfg[113] == 48) {
		f[42] |= 16;
		CP(0xC00B5749, cfg + 113, REG8(0xC00B574A) + 2);
		p += ie_cp_rsn((void *)p);
	}
	blk = HOST_IES + (u32)((s32)(s16)bss * 351);
	CP(p, blk + 3, REG8(blk));
	p += REG8(blk);
	CP(p, blk + 151, REG8(blk + 1));
	p += REG8(blk + 1);
	if ((f[43] & 1) && (u32)(REG8(BSS_APMODE + bss) - 16) <= 12) {
		p += ie_cp_pwr_envelope((void *)p);
		p += ie_c4_build(bss, (volatile u8 *)p);
	}
	CP(p, blk + 175, REG8(blk + 2));
	p += REG8(blk + 2);
	if (cfg[89] == 221) {
		f[42] |= 16;
		CP(0xC00B5731, cfg + 89, 24);
		p += ie_cp_wpa((void *)p);
	}
	if (REG8(WMM_ON) && cfg[161] == 221) {
		CP(0xC00B42E7, cfg + 161, 26);
		CP(p, 0xC00B42E7, 26);
		p += 26;
	}
	len = ie_cp_wsc_beacon(bss, (void *)p) + p - (u32)f - 32;
	H(f) = len;
}

u32 bcn_tmpl(u32 bss, volatile u8 *cfg)
{
	u32 e = 0xC00ACFE8 + 648 * bss, f = e + 48, v, i;

	W(e + 4) = f;
	mac_a2e4(bss, 648);
	H(f + 4) = 0;
	if (!REG8(RADIO_STATE + 64))
		body(bss, cfg, (volatile u8 *)f);
	H(e + 34) = 0;
	REG8(e) = 1;
	REG8(e + 1) = 0;
	H(e + 2) = 0;
	H(e + 8) = 0;
	W(e + 28) = 0x1100;
	v = W(e + 40) & ~0x7F00u;
	if (W(CUR_BAND) == 1) {
		W(e + 40) = v + 0x500;
		REG8(e + 43) = rt_ant();
		v = W(e + 40) & ~0x33u;
	} else {
		W(e + 40) = v;
		REG8(e + 43) = rt_ant();
		v = W(e + 40) & ~0x33u & ~0x8000u;
	}
	W(e + 40) = v & ~0x30u;
	H(e + 24) = 0;
	H(e + 26) = 0;
	REG8(e + 11) = 0;
	W(e + 4) = f;
	MAC(0x2D4) |= 4;
	REG8(e + 13) = TIMPOS(bss) - f - 8;
	W(e + 16) = 0;
	W(e + 20) = 0;
	/* feature bcn2: mac80211 builds the beacons; a zero frame length keeps
	 * the slot (and the TBTT machinery) armed but the hardware sends
	 * nothing - clearing the slot enable bits 0xA2F4 instead also stops
	 * the host beacons (seen 2026-11-22) */
	H(f) = 0;
	if (!W(RADIO_STATE + 44)) {
		H(e + 24) = 0;
		H(e + 26) = 0;
		return MAC_REGS;
	}
	v = MAC(0x618);
	mac_380_count();
	for (i = 0; i < 16; i++) {
		u32 s = 0xC00ACFE8 + 648 * i;

		W(s + 16) = (v * i) << 10;
		H(s + 2) |= 0x8000;
	}
	MAC(0x2D4) |= 0x2000000;
	H(e + 24) = 0;
	H(e + 26) = 0;
	return 16;
}
