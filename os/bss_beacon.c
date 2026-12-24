/* bss_beacon.c - stock leaves still called from open code, open-source.
 *   bss_bcn_on(b)        stock 0x9B30  BSS b beacon enable, re-arm
 *   bss_bcn_off(b)       stock 0x9B58  disable, clear the CSA element state
 *   bss_csa_set(b, p)    stock 0x9B9A  channel switch element from host
 *                        parameters p (count p[2], width by the radio mode)
 *   ac_dis(s, t)         stock 0xAB58  station s: AC t off
 *   ac_en(s, t)          stock 0xAB6A  AC t on, A-MPDU limits
 *   tx_stat_acc(s, fr)   stock 0xAE08  per-station TX attempt / retry counts
 */
#include "os.h"

#define CFG(b)  (BSS_TABLE + 319 * (b))
#define PEND(b) W(BCN_PENDING + 4 * (b))

void bss_bcn_on(u32 b)
{
	u32 c = CFG(b);

	B(c + 60) |= 1;
	PEND(b) = c;
	mac_514_bits(1u << 27, 1);
}

void bss_bcn_off(u32 b)
{
	u32 c = CFG(b);

	B(c + 60) &= ~1u;
	PEND(b) = c;
	H(0xC0003086) = 0;
	B(0xC0003088) = 0;
	ROM_MEMCLR(0xC00030E0, 7);
	mac_514_bits(1u << 27, 1);
}

void bss_csa_set(u32 b, const volatile u8 *p)
{
	u32 X = 0xC0003086, Y = 0xC00030E0;

	if (!p[2])
		return;
	B(X) = 32;
	B(X + 2) = p[2];
	B(X + 1) = 1;
	if ((u32)(B(BSS_APMODE + b) - 16) <= 12) {
		u32 m, v;

		B(Y) = 0xC3;
		m = W(CUR_WIDTH);
		v = B(Y + 2) & ~7u;
		if (m == 1) {
			B(Y + 2) = ((v + 1) & 0xFF) & ~0x38u;
			B(Y + 3) = 18;
			B(Y + 4) = 18;
			B(Y + 1) = 3;
		} else if (m == 4) {
			B(Y + 2) = ((v + 2) & 0xFF) & ~0x38u;
			B(Y + 3) = 18;
			B(Y + 4) = 18;
			B(Y + 5) = 18;
			B(Y + 1) = 4;
		} else {
			B(Y + 2) = (v & 0xFF) & ~0x38u;
			B(Y + 3) = 18;
			B(Y + 1) = 2;
		}
	}
	PEND(b) = CFG(b);
	mac_514_bits(1u << 27, 1);
}

u32 ac_dis(volatile u8 *s, u32 t)
{
	s[578] = s[578] & ~(1u << t);
	return 1;
}

u32 ac_en(volatile u8 *s, u32 t)
{
	s[578] = s[578] | (1u << t);
	if (W(FIXED_RATE_ON))
		return 0;
	return sta_ampdu_lim(s);
}

u32 tx_stat_acc(volatile u8 *s, const volatile u8 *fr)
{
	u32 b = (u32)s, d = W(RETRY_LIMIT) - fr[0], inc = d + 1, x;

	W(b + 4) += inc;
	W(b + 28) += inc;
	x = W(b + 8);
	if (d > 1) {
		x += 2;
	} else {
		W(b + 12) += 1;
		x += inc;
	}
	W(b + 8) = x;
	if (!x) {
		W(b + 12) = 1;
		W(b + 8) = 1;
	}
	W(b + 100) = 0;
	return 1;
}

/* interrupt table 0x18CA0.. (acknowledge, handler) pairs and the host tick
 * timer callback: reached through data / constants only */

u32 irq_hif_ack4(void)		/* stock 0x72CE */
{
	W(0x90009024) &= ~4u;
	hif_c2c_set(2);
	W(HOST_CMD) = 0;
	return 1;
}

u32 irq_hif_ack8(void)		/* stock 0x72EC */
{
	W(0x90009024) &= ~8u;
	hif_c2c_set(0x400);
	W(EVENT_STATE + 32) += 1;
	return 1;
}

u32 irq_mac_mask(void)		/* stock 0x6E22: mask the MAC interrupt until serviced */
{
	W(0x9000800C) = 0x400;
	return 2;
}

u32 irq_host_mask(void)		/* stock 0x724C: mask the host doorbell interrupt */
{
	W(0x9000800C) = 0x100;
	return 2;
}

u32 host_tick_cb(void)		/* stock 0xBBE: timer callback -> host thread tick event */
{
	return rom_q_91e(0, 0x1000, 0, 0);
}
