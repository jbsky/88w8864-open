/* sta_init.c - station rate set-up, airtime ticks, RX gain step, CSA arm, open-source.
 *   rx_gain_step()       stock 0x111D8  CAU RX gain / filter sequence, returns
 *                        register 0xA24
 *   sta_rate_init(s, x)  stock 0xA9F6   rate set from the antenna count (1 if !x),
 *                        apply (0x18D64 = 1 meanwhile)
 *   sta_init(s, id, x)   stock 0xAA38   station rate context defaults + table
 *                        0xC00B57AC + 160 id cleared, then sta_rate_init
 *   tick_tmr_init()      stock 0xB508   airtime tick timer + tables, once
 *   sta_slot_init(i, f)  stock 0xB53A   station slot 0x24938 + 596 i
 *   all_sta_init()       stock 0x8792   sta_slot_init for every station
 *   csa_arm(b, v)        stock 0x8FFC   CSA element of BSS b, pending beacon, MAC 0xA514 bit 27
 * tick_tmr_init: the stock reaches tick_tbl_init (0xAF20) with the registers
 * left by the timer start 0xAAE, which on the first start reloads r0-r3 from
 * stack slots it overwrote with (ticks, resched, 1, 44): the initial rate
 * word is 44 (0x2C).  Passed explicitly here.
 */
#include "os.h"

u32 rx_gain_step(void)
{
	cau_bic(0xAAB, 1);
	cau_bic(0xA9C, 18);
	cau_orr8(0xA9C, 1);
	cau_orr8(0xA7C, 1);
	cau_orr8(0xA23, 48);
	cau_orr8(0xA05, 8);
	cau_orr8(0xA23, 1);
	delay(10);
	cau_orr8(0xA23, 2);
	delay(100);
	return cau_read(0xA24);
}

u32 sta_rate_init(volatile u8 *s, u32 x)
{
	u32 a = rt_ant(), n;

	if (a == 15)
		a = 7;
	n = popcount(a);
	W(0x18D64) = 1;
	if (!x)
		n = 1;
	rate_set_build(s, n & 0xFFFF);
	rate_sta_reset(s);
	W(0x18D64) = 0;
	return 1;
}

u32 sta_init(volatile u8 *s, u32 id, u32 x)
{
	u32 b = (u32)s, i;

	W(b + 4) = 0;
	W(b + 8) = 0;
	W(b + 12) = 0;
	W(b + 16) = 0;
	W(b + 20) = 0;
	W(b + 28) = 0;
	W(b + 24) = 0;
	W(b + 32) = 0;
	W(b + 36) = 0;
	W(b + 96) = 0;
	W(b) = id;
	W(b + 40) = 10;
	ROM_MEMCLR(0xC00B57AC + 160 * id, 160);
	W(b + 568) = 0;
	B(b + 578) = 0;
	B(b + 579) = 0xFF;
	for (i = 0; i < 5; i++)
		B(b + 572 + i) = 0xFF;
	B(b + 577) = 0;
	W(b + 584) = 0xFF;
	sta_rate_init(s, x);
	W(b + 100) = 0;
	W(b + 588) = 0;
	return 1;
}

u32 tick_tmr_init(void)
{
	u32 G = 0x19008, m, idx;

	if (W(G + 12) != 0xFFFFFFFF)
		return 0;
	m = msg_take(0xB319);
	if (m) {
		W(G + 12) = W(m + 4);
		W(m) = 0;
	}
	idx = W(G + 12);
	rtos_timer_start(idx, 1, 1);
	tick_tbl_init(1, 1, 1, 0x2C);
	return 1;
}

void sta_slot_init(u32 i, u32 f)
{
	u32 s;

	irq_save();
	mq_count();
	s = STA_RATES + 4 * (u32)((s32)(s16)i * 149);
	W(s + 592) = 0;
	tick_tmr_init();
	sta_init((volatile u8 *)s, i, f ? 1 : 0);
	irq_restore();
}

void all_sta_init(void)
{
	u32 p;

	irq_save();
	mq_reset();
	while (mq_pop(&p) == 1) {
		u32 k;

		if (!H(p + 10))
			continue;
		k = B(p + 13);
		mq_count_locked();
		sta_slot_init(k, (B(p + 24) & 12) ? 1 : 0);
	}
	irq_restore();
}

void csa_arm(u32 b, u32 v)
{
	ie_ht_set_b((const volatile u8 *)(0xC00B2C20 + 215 + (u32)((s32)(s16)b * 351) + 3), v);
	W(BCN_PENDING + 4 * b) = BSS_TABLE + 319 * b;
	W(0xC00030A8) = v;
	mac_514_bits(1u << 27, 1);
}

void bd_a1_clr(void)	/* stock 0x174E8: board table 0x1CD98 (228 bytes) */
{
	os_memclr((void *)(0x1CCE8 + 176), 228);
}

void cal_grp_clr(void)	/* stock 0x17570: calibration group table 0x1CE7C (620 bytes) */
{
	os_memclr((void *)BOARD_RANGES, 620);
}
