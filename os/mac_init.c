/* mac_init.c - 88W8864 MAC/baseband block bring-up (stock 0xF500), open-source.
 *
 *   mac_init(st)   stock 0xF500, called once at boot from 0xE292 just before
 *                  the radio bring-up (0x11F7E).  Without it the SoC PLL never
 *                  locks.  Clears the MAC counters, programs the MAC/baseband
 *                  register set (register table 0x1AA20: offset, mask, value),
 *                  the host DMA ring pointers and the clock enables.
 * Helpers (stock): 0xF4E8 mac_tx_mask, 0xF4CA mac_ring_init, 0x104A0 + 0x97B2
 * + 0x1036C mac_addr_init, 0x164EA mac_queue_reset, 0x16456 mac_bb_clk,
 * 0x16478 mac_ae80, 0x11DFC mac_reg_table, 0x160D2 mac_rx_cfg.
 * The table loaders 0xF31A (rate tables), 0x14956 (per-station tables) and
 * 0x16116 (key table) are not needed for the PLL (checked on the stock image
 * with them skipped): stock calls here, left out of the jbs0 graft.
 */
#include "os.h"

typedef u32 (*stock_fn1)(void *);
typedef u32 (*stock_fn0)(void);

static void mac_tx_mask(u32 v)
{
	u32 a = v ? 0x151115 : 0x141014, b = v ? 0x45157377 : 0x45155377;

	MAC(0x46C) = ~a;
	MAC(0x470) = ~b;
}

static __attribute__((unused)) void mac_ring_init(void)
{
	MAC(0x9B0) = 0xC00B8100;
	MAC(0x9B4) = 0xC00B8100 + 0x3FC;
	MAC(0x9B8) = 0xC00B8100;
	MAC(0x80C) &= ~0x800u;
}

static void mac_addr_init(void *st)
{
	u32 a = REG32(0x18710), b = REG32(0xC000308C), c = REG32(0xC0003094);

	MAC(0x000) = a;
	MAC(0x004) = b;
	MAC(0x008) = c;
	MAC(0x2F4) = 0;
	MAC(0x320) = 0;
	MAC(0x0B8) = 3;
	MAC(0x0BC) = 0xF;
	MAC(0x0E0) = 0;
	MAC(0x528) = ST16(st, 0x1E) | (u32)ST16(st, 0x20) << 16;
	MAC(0x52C) = ST16(st, 0x22);
	MAC(0x468) = 0x1E;
	MAC(0x67C) = 0x10;
	MAC(0x824) |= 4;
	MAC(0x650) |= 4;
	MAC(0x634) = 0x7E0;
	MAC(0x3C0) = 0;
	MAC(0x4C8) = 0;
}

static void mac_queue_reset(void)
{
	volatile u32 *q = (volatile u32 *)BA_CTRL;
	u32 i;

	for (i = 0; i < 8; i++) {
		q[5 * i] = 0;
		q[5 * i + 1] = 0;
		q[5 * i + 2] = 1;
		q[5 * i + 3] = 0;
		q[5 * i + 4] = 0;
	}
	q[0x74 / 4] = 1;
	q[0x88 / 4] = 1;
}

static void mac_bb_clk(void)
{
	MAC(0xE58) = 0x460;
	MAC(0xE08) = 0x10;
	MAC(0x544) = 4;
	MAC(0xE00) |= 1;
}

static void mac_reg_table(void)
{
	const u32 *t = (const u32 *)0x1AA20;

	for (; (t[0] & 0xFFFF) != 0xFFFF; t += 3)
		MAC(t[0] & 0xFFFF) = (MAC(t[0] & 0xFFFF) & ~t[1]) | t[2];
}

void mac_init(void *st)
{
	u32 o, v;

	MAC(0x53C) = 0x0C0C0C0C;
	for (o = 0x40; o <= 0x7C; o += 4)
		MAC(o) = 0;
	for (o = 0x930; o <= 0x96C; o += 4)
		MAC(o) = 0;
	for (o = 0x18; o <= 0x2C; o += 4)
		MAC(o) = 0;
	MAC(0x18) = 0;
	MAC(0x1C) = 0;
	MAC(0x10) = 0;
	MAC(0x14) = 0;
	MAC(0x2A0) = 0xE;
	MAC(0x2A4) = 4;
	MAC(0x618) = 0x64;
	MAC(0x620) = 1;
	for (o = 0x260; o <= 0x27C; o += 4)
		MAC(o) = 0;
	mac_tx_mask(REG32(SOFTAP_MODE));
	mac_ring_init();	/* stock host DMA rings: not in the jbs0 graft */
	mac_addr_init(st);
	MAC(0x300) |= 0x80002642;
	MAC(0x300) &= ~0x800000u;
	MAC(0x824) |= 0x20000000;
	MAC(0x824) &= ~0x40000000u;
	MAC(0x2D4) &= ~0x4000u;
	mac_queue_reset();
	mac_bb_clk();
	rate_state_init((void *)st);
	MAC(0x2D4) |= 0x40;
	MAC(0x640) = 0x1BB;
	ba_init((u32)st);
	MAC(0x824) |= 0x2000000;
	MAC(0xE00) = (MAC(0xE00) & 0xFFFF) | 0x40 | 0xB40000;
	MAC(0x824) |= 0x1000000;
	MAC(0x874) &= ~0xEu;
	MAC(0x514) = 0x9402A8C2;
	MAC(0x544) |= 0x80000000;
	MAC(0x544) |= 0x200;
	MAC(0x544) |= 0x400000;
	MAC(0x820) = 0x10800;
	MAC(0x518) = 0;
	v = MAC(0x510);				/* read, then cleared */
	(void)v;
	MAC(0x510) = 0;
	MAC(0xE80) = (MAC(0xE80) & ~2u) | 0x81;
	MAC(0x70C) &= ~2u;
	MAC(0x47C) |= 1;
	mac_reg_table();
	if (ST32(st, 0x160))
		MAC(0x2D4) |= 0x10000;
	else
		MAC(0x2D4) &= ~0x10000u;
	MAC(0x2D4) |= 0x20000000;
	MAC(0x82C) = 0x10028;
	MAC(0x914) &= ~0x4000u;
	MAC(0x868) |= 3;
	cam_init();
	MAC(0xD78) = ST16(RADIO_STATE, 0xA) ? 0x7F : 0x77;
	MAC(0xDD0) = 0x110;
}
