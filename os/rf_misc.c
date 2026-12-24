/* rf_misc.c - small radio helpers, open-source.
 *   cau_read_m5(reg) / cau_write_m5(reg, v)  stock 0xE844 / 0xE8B0 (bus mode 5)
 *   cau_chains_test(lo, mask)                 stock 0x10742
 *   cau_xb2_set(v)                            stock 0x10DE4
 *   rf_cal_set8(a, b) / rf_cal_set4(a, b)     stock 0xE052 / 0xE0AA
 *   rf_dpd_load(buf)                          stock 0xED18
 *   mac_tbl_clear()                           stock 0x16084 (+0x163DE, 0x163FC)
 *   rf_measure(ch, pass, mode, val, exp)      stock 0xB758
 */
#include "os.h"

#define SOC_48          0x80002048
#define CAU_DATA        0xB0000224
#define CAU_ADDR        0xB0000228

u32 cau_read_m5(u32 reg)
{
	u32 v;

	cau_mode(5);
	REG32(SOC_48) &= ~0x80;
	REG32(CAU_ADDR) = reg;
	v = REG32(CAU_DATA) & 0xFF;
	cau_wait();
	return v;
}

void cau_write_m5(u32 reg, u32 v)
{
	cau_mode(5);
	REG32(SOC_48) &= ~0x80;
	REG32(CAU_ADDR) = reg;
	REG32(CAU_DATA) = v;
	cau_wait();
	REG32(SOC_48) |= 0x80;
	REG32(CAU_ADDR) = reg;
	REG32(CAU_DATA) = v;
	cau_wait();
}

/* non-zero if (reg & mask) is set on all four chains A..D */
u32 cau_chains_test(u32 lo, u32 mask)
{
	u32 c, all = mask;

	for (c = 0; c < 4; c++)
		all &= cau_read((0xA00 + (c << 8)) | lo) & mask;
	return all ? 1 : 0;
}

u32 cau_xb2_set(u32 v)
{
	u32 c, r = 0, n = 0;

	TRACE(0x22);
	while (!cau_chains_test(0xB2, v)) {
		POLL_GUARD(n, 2, 100000);
		delay(10);
	}
	for (c = 0; c < 4; c++) {
		cau_write(0xAB2 + (c << 8), v);
		r = cau_read(0xAB2 + (c << 8));
	}
	return r;
}

u32 rf_cal_set8(u32 a, u32 b)
{
	u32 c, r;

	(void)a;
	(void)b;
	rf_cal_reset();
	for (c = 0; c < 4; c++) {
		r = (0xA00 + (c << 8)) | 0x47;
		cau_write(r, cau_read(r) | 8);
		cau_write(0xA05 + (c << 8), cau_read(0xA05 + (c << 8)) | 0x40);
		cau_write(r, cau_read(r) & 0xF7);
	}
	return 0;
}

u32 rf_cal_set4(u32 a, u32 b)
{
	u32 c, r;

	(void)a;
	(void)b;
	rf_cal_reset();
	for (c = 0; c < 4; c++) {
		r = (0xA00 + (c << 8)) | 0x47;
		cau_write(r, cau_read(r) | 8);
		cau_write(r, cau_read(r) | 4);
		cau_write(r, cau_read(r) & 0xF7);
	}
	return 0;
}

#define DPD_COEF        ((volatile u16 *)0x2DE38)
#define DPD_VALID       (*(volatile u32 *)0x19020)

u32 rf_dpd_load(const u16 *buf)
{
	u32 i;

	for (i = 0; i < 16; i++)
		DPD_COEF[i] = buf[i];
	DPD_VALID = 1;
	return 1;
}

/* MAC memory table access through 0x8000A974 (cmd) / A978 / A97C (data) */
#define MT_CMD          0x8000A974
static void mt_write(u32 sel, u32 idx, u32 d0, u32 d1)
{
	REG32(MT_CMD + 4) = d0;
	REG32(MT_CMD + 8) = d1;
	u32 n = 0;

	REG32(MT_CMD) = sel | idx | 0x20000;
	while ((int)REG32(MT_CMD) < 0) {
		POLL_GUARD(n, 3, 1000000);
	}
}

static void mt_read(u32 sel, u32 idx, u32 *d0, u32 *d1)
{
	u32 n = 0;

	REG32(MT_CMD) = sel | idx | 0x10000;
	while ((int)REG32(MT_CMD) < 0) {
		POLL_GUARD(n, 4, 1000000);
	}
	*d0 = REG32(MT_CMD + 4);
	*d1 = REG32(MT_CMD + 8);
}

void mac_tbl_clear(void)
{
	u32 i, d0 = 0, d1 = 0;

	mt_write(0x140000, 0, 0xFFFE, 0);
	for (i = 1; i < 32; i++) {
		mt_read(0x40000, i, &d0, &d1);
		mt_write(0x40000, i, d0, d1 & ~0x40000);
	}
	mt_write(0x140000, 0, 0, 0);
}

static const u16 rd_meas[4] = { 0x3C8, 0x48E, 0x491, 0x494 };

void rf_measure(u32 ch, u32 pass, u32 mode, volatile u32 *val, u32 *exp)
{
	u32 t, hi = 0, mid = 0, lo = 0;

	rf_wr(0x652, 0x80);
	rf_wr(0x4F, 0xA1);
	cau_write(0x155 + (ch << 8), 0xFF);
	cau_write(0x156 + (ch << 8), 0x39);
	cau_write(0x158 + (ch << 8), 0x10);
	cau_write(0x1B1 + (ch << 8), 1);
	rf_wr(0x385, rf_rd(0x385) & 0x7F);
	rf_wr(0x10B, rf_rd(0x10B) | 0x80);
	if (ch < 4) {
		rf_wr(0x3B6, ch == 0 ? 0x10 : 0);
		rf_wr(0x3CD, ch == 0 ? 0 : 8 >> ch);
	}
	rf_wr(0x3B8, 0x38);
	t = rf_rd(0x3B9);
	rf_wr(0x3B9, pass ? t | 4 : t & 0xFB);
	if (mode == 1) {
		rf_wr(0x3B9, (rf_rd(0x3B9) & 0xBF) | 0x80);
		(void)rf_rd(0x3B9);
	} else if (mode == 2) {
		rf_wr(0x3B9, rf_rd(0x3B9) | 0xC0);
		(void)rf_rd(0x3B9);
	}
	delay(4000);
	rf_wr(0x3B7, 0x80);
	delay(10000);
	t = rf_rd(0x3B8);
	{
		u32 n = 0;

		while (!(t & 0x80)) {
			POLL_GUARD(n, 5, 200);
			t = rf_rd(0x3B8);
			delay(10000);
		}
	}
	delay(1000);
	if (ch < 4) {
		hi = rf_rd(rd_meas[ch]);
		mid = rf_rd(rd_meas[ch] + 1);
		lo = rf_rd(rd_meas[ch] + 2);
	}
	*val = (lo & 0xFF) + ((mid & 0xF) << 8);
	*exp = hi & 0x3F;
	rf_wr(0x3B7, 0);
	rf_wr(0x3B9, rf_rd(0x3B9) & 0x7F);
	(void)rf_rd(0x3B9);
	rf_wr(0x10B, rf_rd(0x10B) & 0x7F);
	rf_wr(0x385, rf_rd(0x385) | 0x80);
}
