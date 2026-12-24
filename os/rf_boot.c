/* rf_boot.c - 88W8864 boot-time RF bring-up steps of stock 0xE292, open-source.
 *
 *   cau_table_m4(tbl)      stock 0xE810  bus mode 4: write each (reg, val) u16
 *                                        pair until (0xFF, 0xFF)
 *   rf_boot_regs(st)       stock 0x11B1A mode-4 table 0x1A9DE; single-chain
 *                                        boards (st16[0xA] == 1) also set
 *                                        mode-4 regs 0x24 = 0x14, 0x57 = 1
 *   rf_boot_dual()         stock 0x11B48 dual-pass table 0x1A9FA
 *   rf_cal_upload()        stock 0x11964 per-chain enables, then streams the
 *                                        calibration table (SQRAM 0xC00031FC:
 *                                        u16 length, coefficients) into the
 *                                        CAU raw space 0x8000+; returns 0 when
 *                                        CAU 0x{A..D}19 bit1 is set on every
 *                                        chain afterwards, else 1
 */
#include "os.h"

#define CAU_MODE_REG	0xB0000204u
#define CAU_STAT	0xB000021Cu
#define CAU_DATA	0xB0000224u
#define CAU_ADDR	0xB0000228u
#define CAU_STREAM	0xB0000230u
#define CAL_TABLE	0xC00031FCu

void cau_table_m4(const u16 *t)
{
	cau_mode(4);
	for (;; t += 2) {
		if (t[0] == 0xFF && t[1] == 0xFF)
			break;
		REG32(CAU_ADDR) = t[0];
		REG32(CAU_DATA) = t[1];
		cau_wait();
	}
	cau_wait();
}

void rf_boot_regs(void *st)
{
	cau_table_m4(TBL(0x1A9DE));
	if (ST16(st, ST_CHAINS16) == 1) {
		cau_write_m4(0x24, 0x14);
		cau_write_m4(0x57, 1);
	}
}

void rf_boot_dual(void)
{
	cau_table_dual(TBL(0x1A9FA));
}

static void stream_wait(void)
{
	u32 n = 0;

	while (REG8(CAU_STAT) & 1)
		POLL_GUARD(n, 9, 1000000);
}

u32 rf_cal_upload(void)
{
	const u16 *t = (const u16 *)(CAL_TABLE + 2);
	u32 len = REG16(CAL_TABLE), i, ok = 1, n = 0;
	u32 c;

	for (c = 0xA07; c <= 0xD07; c += 0x100)
		cau_orr8(c, 1);
	cau_orr8(0xA12, 0x80);
	delay(0x14);
	for (c = 0xA02; c <= 0xD02; c += 0x100)
		cau_orr8(c, 1);
	REG16(CAU_STREAM) = 0;
	cau_orr8(0xAB0, 0x1F);
	for (c = 0xBB0; c <= 0xDB0; c += 0x100)
		cau_orr8(c, 0x17);
	cau_write(0xAB3, 0);
	stream_wait();
	REG16(CAU_MODE_REG) |= 0x4000;
	REG16(CAU_STREAM) = 3;
	cau_write(0x8000, len);
	for (i = 0; i < len; i = (i + 2) & 0xFFFF)
		cau_write(0x8000 + i, *(const u16 *)((const u8 *)t + i));
	cau_write(0x8000, *(const u16 *)((const u8 *)t + i));
	stream_wait();
	REG16(CAU_MODE_REG) &= ~0x4000;
	REG16(CAU_STREAM) = 0;
	while (!cau_chains_test(0xB2, 0x20))
		POLL_GUARD(n, 10, 100000);
	if (cau_chains_test(0x19, 2))
		ok = 0;
	return ok;
}
