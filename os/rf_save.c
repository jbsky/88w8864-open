/* rf_save.c - RF state save/restore around the first PLL lock pass, and
 * small helpers of rf_pass1 (stock 0xCAC8), open-source.
 *   rf_pll_gate(st, on)  stock 0xCA54
 *   rf_save()            stock 0xC5B6  CAU + regfile backup
 *   rf_restore()         stock 0xC7E0  restore of that backup (all 4 chains)
 *   rf_dpd_tbl(st)       stock 0xEF40  per-channel table from the host data
 */
#include "os.h"

#define MAC_A924        0x8000A924
#define BAK             ((volatile u32 *)0x1C4E0)   /* backup area (DTCM) */

void rf_pll_gate(void *st, u32 on)
{
	if (on) {
		REG32(MAC_A924) |= 0xF10001 | (ST32(st, 0x4C) << 4);
		REG32(MAC_A924) |= 0x20000000;
		rf_or(0x2A, 8);
		rf_wr(0x2B, 0xE0);
		rf_wr(0x13F, (rf_rd(0x13F) & ~0xF0) | 0x60);
	} else {
		REG32(MAC_A924) &= ~0xF000F0;
		REG32(MAC_A924) &= ~0x20000000;
		rf_bic(0x2A, 8);
		rf_wr(0x2B, 0xC0);
		rf_bic(0x13F, 0xF0);
	}
}

/* CAU registers of chain A saved at BAK[0..13] */
static const u16 cau_regs[14] = {
	0x102, 0x104, 0x12D, 0x1A2, 0x1A7, 0x1AB, 0x1AC, 0x1B4, 0x1C8,
	0x156, 0x157, 0x158, 0x1B0, 0x1B1,
};
/* regfile registers saved at BAK[14..46] */
static const u16 rf_regs[33] = {
	0x008, 0x02D, 0x02E, 0x080, 0x0DD, 0x179, 0x17B, 0x204, 0x354, 0x451,
	0x288, 0x28B, 0x28C, 0x3B8, 0x3B9, 0x02C, 0x031, 0x032, 0x033, 0x036,
	0x037, 0x038, 0x04F, 0x05A, 0x135, 0x3B6, 0x3CB, 0x3CE, 0x3CF, 0x3D0,
	0x408, 0x494, 0x495,
};

void rf_save(void)
{
	u32 i;

	TRACE(0x51);
	BAK[-4] = cau_read(0xA04);
	BAK[-5] = cau_read(0xA06);
	BAK[-3] = cau_read(0xA07);
	BAK[-2] = cau_read(0xA48);
	BAK[1] = cau_read(0x104);
	BAK[0] = cau_read(0x102);
	for (i = 2; i < 14; i++)
		BAK[i] = cau_read(cau_regs[i]);
	/* stock order: 3 regs, the last 18, then the 12 in between */
	for (i = 0; i < 3; i++)
		BAK[14 + i] = rf_rd(rf_regs[i]);
	for (i = 15; i < 33; i++)
		BAK[14 + i] = rf_rd(rf_regs[i]);
	for (i = 3; i < 15; i++)
		BAK[14 + i] = rf_rd(rf_regs[i]);
	BAK[48] = cau_read_m5(0x3A);
	BAK[49] = cau_read_m4(0x0E);
	BAK[50] = REG32(MAC_A924);
}

void rf_restore(void)
{
	u32 c, i, r;

	TRACE(0x61);
	for (c = 0; c < 4; c++) {
		cau_write(0xA04 + (c << 8), BAK[-4]);
		cau_write(0xA07 + (c << 8), BAK[-3]);
		cau_write((0xA00 + (c << 8)) | 0x48, BAK[-2]);
	}
	for (c = 0; c < 4; c++) {
		for (i = 0; i < 14; i++) {
			r = cau_regs[i];
			if (r == 0x104)
				continue;
			if (r == 0x156 || r == 0x1B0)
				cau_write(r - 1 + (c << 8), 0);
			cau_write(r + (c << 8), BAK[i]);
		}
	}
	for (i = 0; i < 33; i++)
		rf_wr(rf_regs[i], BAK[14 + i]);
	cau_write_m5(0x3A, BAK[48]);
	cau_write_m4(0x0E, BAK[49]);
	REG32(MAC_A924) = BAK[50];
}

#define G_DPD_EN        (*(volatile u8 *)0x18A91)
#define T_DPD           ((const volatile u8 *)0x1C5D4)  /* [3] = n, then n x 20 B */

void rf_dpd_tbl(void *st)
{
	const volatile u8 *p = T_DPD + 4;
	u16 buf[16];
	int n, i;

	if (!G_DPD_EN)
		return;
	n = T_DPD[3];
	for (i = 0; i < n; i++, p += 20)
		if (p[0] == ST32(st, 0xDC))
			break;
	if (i >= n)
		return;
	for (i = 0; i < 16; i++)
		buf[i] = p[1 + i];
	rf_dpd_load(buf);
}

/* poll CAU reg until (reg & mask) (stock 0x118DE) */
static void cau_poll(u32 reg, u32 mask)
{
	u32 n = 0;

	while (!(cau_read(reg) & mask)) {
		POLL_GUARD(n, 1, 100000);
		delay(10);
	}
}

static void cau_rmw(u32 reg, u32 clr, u32 set)
{
	cau_write(reg, (cau_read(reg) & ~clr) | set);
}

#define CH(r, c)        ((r) + ((c) << 8))

/* stock 0xC24A: first calibration of rf_pass1 (st, a, b) */
u32 rf_cal1(void *st, u32 a, u32 b)
{
	u32 c;

	TRACE(0x31);
	if (!a) {
		for (c = 0; c < 4; c++) {
			cau_write(CH(0x1B4, c), 1);
			cau_write(CH(0x1A7, c), 0x82);
		}
	}
	cau_write(0xA06, 0x3B);
	for (c = 0; c < 4; c++)
		cau_rmw(CH(0x15D, c), 4, 8);
	for (c = 0; c < 4; c++)
		cau_write(CH(0x189, c), 0x18);
	for (c = 0; c < 4; c++)
		cau_write(CH(0x103, c), cau_read(CH(0x103, c)) & 0xCF);
	for (c = 0; c < 4; c++)
		cau_rmw(CH(0x15D, c), 0x10, 0x20);
	REG32(MAC_A924) = 0xF100F1;
	rf_wr(0x451, rf_rd(0x451) | 0x38);
	rf_wr(0x80, rf_rd(0x80) | 0xC0);
	rf_wr(0xDD, rf_rd(0xDD) | 2);
	REG32(MAC_A924) = 0xF100F1;
	for (c = 0; c < 4; c++)
		cau_poll(CH(0xAC4, c), 1);
	rf_cal_loop(st);
	delay(4000);
	for (c = 0; c < 4; c++)
		cau_poll(CH(0xAC4, c), 2);
	rf_cal_set8(a, b);
	for (c = 0; c < 4; c++)
		cau_poll(CH(0xAB2, c), 0x80);
	for (c = 0; c < 4; c++) {
		cau_write(CH(0xA47, c), cau_read(CH(0xA47, c)) | 1);
		cau_write(CH(0xA05, c), cau_read(CH(0xA05, c)) | 0x40);
		cau_write(CH(0xA47, c), cau_read(CH(0xA47, c)) & 0xFE);
	}
	for (c = 0; c < 4; c++)
		cau_poll(CH(0xAB2, c), 2);
	rf_cal_set4(a, b);
	rf_cal_reset();
	for (c = 0; c < 4; c++) {
		cau_write(CH(0xA47, c), cau_read(CH(0xA47, c)) | 2);
		cau_write(CH(0xA47, c), cau_read(CH(0xA47, c)) & 0xFB);
	}
	rf_cal_reset();
	for (c = 0; c < 4; c++) {
		cau_write(CH(0xA47, c), cau_read(CH(0xA47, c)) & 0xFD);
		cau_write(CH(0xA05, c), cau_read(CH(0xA05, c)) & 0xBF);
	}
	return cau_xb2_set(1);
}
