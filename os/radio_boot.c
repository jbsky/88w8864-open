/* radio_boot.c - 88W8864 radio bring-up sequence (stock 0xE292), open-source.
 *
 *   radio_boot(st)    stock 0xE292, called once from the boot path (0x56E)
 *                     with st = 0x1E758; returns 1.
 * Steps (stock):
 *   soc_clk_init      0xE1BE  SoC clock/reset sequence, chip-rev dependent
 *                             extra step (id 0x46, rev >= 2), register table
 *                             0x1ACA8 (0x11E2A), CAU bus to mode 4/5 state,
 *                             MAC+0x800 = 1
 *   st_rf_variant     0xE274  st16[0x18] = (0xB0000418 == 0xCC)
 *   st_board_cbs      0x171A4 board callbacks st+0x100..0x11C
 *   st_chip_ids       0x16C64 chip id/rev, MAC+0x814, regfile 0/1, CAU 0/1
 *   host_mem_init     0x124DC SQRAM 0xC0002000 = 0, clear 0xC0002540 (0x50 B),
 *                             0x80000C1C..C24
 *   mac_e840_init     0xEF94  four MAC 0xE840 queue slots
 *   cau_serial_init   0xE988  (cau_init.c)
 *   board_data_load   0x17B48 board data (EEPROM / host copy), board_parse.c
 *   rf_boot_regs/rf_boot_dual/rf_cal_upload/mac_init  (rf_boot.c, mac_init.c)
 *   st_soc_6c           0xE286  st16[0x1A] = SoC 0x6C bits 29:28
 *   rf_orch           0x11F7E
 *   dma_init          0x12DD0 host DMA engine 0x9000A000
 */
#include "os.h"

#define SOC(o)		REG32(0x80002000u + (o))
#define DMA(o)		REG32(0x9000A000u + (o))

static void spin(void)
{
	u32 i;

	for (i = 0; i < 0x7D0; i++)
		__asm__ volatile("");
}

void soc_reg_table(void)
{
	const u32 *t = (const u32 *)0x1ACA8;

	for (; t[0] != 0xFFFF; t += 3) {
		REG32(t[0]) &= ~t[1];
		REG32(t[0]) |= t[2];
	}
}

void soc_clk_init(void)
{
	u32 id;

	SOC(0x40) |= 0x80;
	spin();
	SOC(0x48) &= ~0x200000u;
	spin();
	SOC(0x48) |= 0x200000;
	SOC(0x48) &= ~0x80000u;
	spin();
	SOC(0x48) |= 0x80000;
	SOC(0x30) |= 0xE70;
	SOC(0x40) &= ~0x3000u;
	SOC(0x40) &= ~0x30000u;
	id = SOC(0x18);
	if ((id >> 16) == 0x46 && (id & 0xFF) >= 2) {
		SOC(0x40) |= 0x30000;
		delay(1);
		SOC(0x30) |= 6;
		delay(1);
		SOC(0x40) &= ~0x30000u;
	}
	soc_reg_table();
	REG32(0xB0000204) = 0xB50;
	REG32(0xB0000228) = 0x63;
	REG32(0xB0000224) &= ~4u;
	MAC(0x800) = 1;
}

void st_rf_variant(void *st)
{
	ST16(st, 0x18) = REG32(0xB0000418) == 0xCC;
}

/* the two board callbacks that had no redirected stock entry (still ran stock code) */

void st_board_cbs(void *st)
{
	ST32(st, 0x100) = 0x16CA9;
	ST32(st, 0x108) = 0x16FAF;
	ST32(st, 0x10C) = 0x16FBD;
	ST32(st, 0x118) = 0x16EEF;
	ST32(st, 0x110) = (u32)board_rf_tbl;
	ST32(st, 0x114) = 0x16F5F;
	ST32(st, 0x11C) = (u32)rt_cls;
	ST32(st, 0x104) = 0x16E49;
}

void st_chip_ids(void *st)
{
	u32 id = SOC(0x18);

	ST16(st, 0xA) = id & 0xFF;
	ST16(st, 0x8) = id >> 16;
	ST32(st, 0x14) = MAC(0x814);
	ST16(st, 0x10) = rf_rd(0);
	ST16(st, 0x12) = rf_rd(1);
	ST16(st, 0xC) = cau_read(0);
	ST16(st, 0xE) = cau_read(1);
}

void host_mem_init(void)
{
	REG32(HOST_CMD) = 0;
	ROM_MEMCLR(HOST_RINGS, 0x50);
	REG32(0x80000C20) = 0x801F;
	REG32(0x80000C1C) = 0;
	REG32(0x80000C24) = 0x801F;
}

void mac_e840_init(void)
{
	u32 i;

	for (i = 0; i < 16; i += 4) {
		MAC(0xE840 - 0xA000 + i) = 0;
		MAC(0xE880 - 0xA000 + i) = 1;
		MAC(0xE8A0 - 0xA000 + i) = 0;
		MAC(0xE890 - 0xA000 + i) = 0;
	}
}

void st_soc_6c(void *st)
{
	ST16(st, 0x1A) = (SOC(0x6C) >> 28) & 3;
}

void dma_init(void)
{
	SOC(0x1C) &= ~0x4000u;
	DMA(0x140) = 0xC00B8500;
	DMA(0x144) = 0xC00B8500 + 0x1C00;
	DMA(0x100) |= 0x1000000;
	DMA(0x104) |= 0x10000;
	DMA(0x14) = 0xC00BA21C;
	DMA(0x0) = (DMA(0x0) & ~0x1Fu) | 0x10;
	DMA(0x0) |= 0x4000;
	DMA(0x0) |= 0x2000;
	DMA(0x8) = MAC_REGS;
	DMA(0x10) = (DMA(0x10) & ~0xFFu) + 1;
	DMA(0xC) = 0xC00BA11C;
	DMA(0x24) = 0xFF00FF;
	DMA(0x2C) = 0xFF00FF;
	DMA(0x34) = 0xAC0D0D0D;
}

int radio_boot(void *st)
{
	soc_clk_init();
	st_rf_variant(st);
	st_board_cbs(st);
	st_chip_ids(st);
	host_mem_init();
	mac_e840_init();
	cau_serial_init();
	board_data_load(0, 0, 0, 0, st);	/* 0x17B48 */
	rf_boot_regs(st);
	rf_boot_dual();
	rf_cal_upload();
	mac_init(st);
	st_soc_6c(st);
	rf_orch(st);
	dma_init();
	return 1;
}
