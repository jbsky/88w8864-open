/* csa.c - channel switch announcement, open-source.
 *   csa_reset(b)      stock 0x9490  clear the CSA state (16 BSS counters, the
 *                     announced channel / mode bytes, the element at 0xC00030D0)
 *                     and re-arm BSS b's beacon
 *   csa_ie_upd(p)     stock 0x9518  HT operation element of p: primary channel
 *                     and secondary-channel offset from the announced values
 *   csa_ie_bss(b)     stock 0x955E  the same on BSS b's beacon element block
 *   csa_tick(b)       stock 0x956E  per beacon of BSS b: count the CSA down; at
 *                     the switch, set the new channel / width, reload the rate
 *                     state, switch the radio, rebuild the beacon; then stop the
 *                     beacon kick when no BSS is pending
 */
#include "os.h"

#define CS      0xC00ACF64u
#define CN(i)   REG8(0xC00ACF54 + (i))
#define PEND(i) REG32(BCN_PENDING + 4 * (i))

void csa_reset(u32 b)
{
	u32 i, e = 0xC00030D0;

	for (i = 0; i < 16; i++) {
		REG32(CS + 4 * i) = 0;
		CN(i) = 0;
	}
	REG8(CS + 64) = 0;
	REG8(CS + 65) = 0;
	REG8(CS + 66) = 0;
	REG8(CS + 67) = 0;
	REG8(e + 1) = 0;
	REG32(e) = 0;
	REG8(e + 4) = 0;
	os_memclr((void *)(e + 5), 5);
	PEND(b) = BSS_TABLE + 319 * b;
	mac_514_bits(1u << 27, 1);
}

u32 csa_ie_upd(const volatile u8 *p)
{
	volatile u8 *e = (volatile u8 *)ie_find(p, 61);
	u32 m, v;

	if (!e)
		return 0;
	e[2] = REG8(CS + 64);
	m = REG8(CS + 65);
	if (m == 4 || m == 5) {
		v = (e[3] & ~3u) | (REG8(CS + 66) & 3);
		e[3] = v;
		e[3] = (v & 0xFF) | 4;
	} else {
		v = e[3] & ~3u;
		e[3] = v;
		e[3] = (v & 0xFF) & ~4u;
	}
	return (u32)e;
}

u32 csa_ie_bss(u32 b)
{
	return csa_ie_upd((const volatile u8 *)(HOST_IES + (u32)((s32)(s16)b * 351) + 3));
}

void csa_tick(u32 b)
{
	u32 cfg, k;

	if (REG32(CS + 4 * b) != 1) {
		if (PEND(b)) {
			bcn_tmpl(b & 0xFF, (volatile u8 *)PEND(b));
			PEND(b) = 0;
		}
		goto chk;
	}
	cfg = BSS_TABLE + 319 * b;
	if (CN(b) != 1) {
		CN(b) = CN(b) - 1;
	} else {
		u32 w = 0, m;

		if (!REG8(BSS_GLOBALS)) {
			REG32(CUR_CHANNEL) = REG8(CS + 64);
			REG32(RADIO_STATE + 240) = REG8(CS + 67);
			REG32(RADIO_STATE + 236) = (REG8(CS + 67) & 1) ? 0 : 1;
			m = REG8(CS + 65);
			if (m == 1) {
				w = 2;
				REG32(RADIO_STATE + 236) = 0;
			} else if (m == 2) {
				REG32(RADIO_STATE + 236) = 0;
				REG32(RADIO_STATE + 240) = 0;
			} else if (m == 5) {
				w = 4;
			} else {
				w = 1;
			}
			if (REG32(CUR_WIDTH) != w) {
				REG32(CUR_WIDTH) = w;
				rate_state_init((void *)RADIO_STATE);
			}
			chan_switch();
		}
		PEND(b) = cfg;
		if (!REG8(BSS_GLOBALS)) {
			REG8(cfg + 52) = REG8(CS + 64);
			csa_ie_bss(b & 0xFF);
		}
		csa_reset(b & 0xFF);
		MAC(0x514) |= 0x880;
		if (!REG8(BSS_GLOBALS))
			hif_c2c_set(0x1000);
	}
	PEND(b) = cfg;
	bcn_tmpl(b & 0xFF, (volatile u8 *)cfg);
	PEND(b) = 0;
chk:
	for (k = 0; k < 16; k++)
		if (PEND(k))
			break;
	if (k == 16 && !REG32(CS + 64))
		mac_514_bits(1u << 27, 0);
}

/* stock 0xB1F8: EDCA profile switch for queue 2 by the current rate's airtime
 * (rate word w of station table entry sta): profile 3 when slow enough, else
 * 2; on a change, the queue's AIFS / CW / TXOP from the profile at 0x1E7B0 */
void edca_adapt(const volatile u32 *w, const volatile u8 *sta)
{
	u32 p = 2;

	if (REG32(FIXED_RATE_ON) || sta[578])
		return;
	if (REG32(OPT_LEVEL) && REG32(0x19010) == 1) {
		u32 x = *w, v, thr;

		if (!(x & 3)) {
			v = *(volatile u16 *)(0x18D90 + 2 * ((x >> 8) & 0x7F));
			thr = 5;
		} else {
			v = *(volatile u16 *)(0x18DAC + 4 * ((x >> 8) & 0x7F) + 2 * ((x >> 4) & 3));
			thr = 60;
		}
		if ((v >> 1) >= thr)
			p = 3;
	}
	if (REG32(AIRTIME + 44) == p)
		return;
	REG32(AIRTIME + 44) = p;
	mac_a0_set(2, REG32(RADIO_STATE + 16 * p + 88));
	mac_260_set(2, REG32(RADIO_STATE + 16 * p + 100));
	tbtt_slot(2, REG32(RADIO_STATE + 16 * p + 96));
}
