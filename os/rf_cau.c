/* rf_cau.c - per band CAU (RF) programming, open-source.
 *   rf_cau_sel(st, idx)  stock 0x10898
 *   rf_cau_5g(st, idx)   stock 0x10772 (5 GHz sub-band tables)
 */
#include "os.h"

/* fn(reg) on the four RF chains A..D (reg, reg + 0x100, ..) */
static void chains(void (*fn)(u32, u32), u32 reg, u32 bits)
{
	u32 i;

	for (i = 0; i < 4; i++)
		fn(reg + (i << 8), bits);
}

void rf_cau_5g(void *st, u32 idx)
{
	u32 f = ST32(st, ST_FREQ);
	const u8 *tbl;

	if (!f) {
		if (!ST32(st, ST_BAND))
			f = ((const u16 *)0x19954)[idx];
		else
			f = ((const u16 *)0x19970)[((const u8 *)0x19854)[idx]];
	}
	/* 5 GHz sub-band tables, 28 bytes each, by frequency (MHz * 10) */
	if (f <= 50000)
		tbl = (const u8 *)0x1A936;
	else if (f <= 51250)
		tbl = (const u8 *)0x1A936 + 28;
	else if (f <= 53200)
		tbl = (const u8 *)0x1A936 + 56;
	else if (f <= 54950)
		tbl = (const u8 *)0x1A936 + 84;
	else if (f <= 57000)
		tbl = (const u8 *)0x1A936 + 112;
	else if (f <= 59050)
		tbl = (const u8 *)0x1A936 + 140;
	else
		tbl = 0;			/* as stock: table at address 0 */
	cau_table(tbl);
	if (ST16(st, ST_CHAINS16) < 2)
		return;
	cau_table(TBL(0x1A4CA));
	if (ST32(st, ST_WIDTH) == 4)
		cau_write(0x55D, 0x92);
	chains(cau_bic, 0x149, 1);
	chains(cau_bic, 0x14A, 0xF);
	chains(cau_orr8, 0x14A, f <= 51250 ? 2 : 1);
}

void rf_cau_sel(void *st, u32 idx)
{
	const void *(*cb)(void *) = (const void *(*)(void *))ST32(st, ST_CB_CAUTBL);
	const void *t;

	cau_table(ST32(st, ST_BAND) ? TBL(0x1A3C6) : TBL(0x1A2F2));
	t = cb(st);
	if (t)
		cau_table(t);
	if (ST32(st, ST_BAND) == 1)
		rf_cau_5g(st, idx);
	cau_write(0x11, 3);
	chains(cau_bic, 0x19F, 4);
	if (ST16(st, ST_CHAINS16) < 2)
		return;
	cau_write(0xADB, 0xA5);
	cau_write(0x547, 0x70);
	chains(cau_orr8, 0x19F, 4);
	chains(cau_bic, 0xA66, 0x20);
}
