/* board_parse.c - 88W8864 board data parser (stock 0x17B48 / 0x15F38), open-source.
 *
 * At boot the board data (MAC address, per-band frequency ranges, power and
 * calibration records) comes from the serial EEPROM, or from a copy the host
 * driver provides (host address at SQRAM 0xC00BBFF0, magic at 0xC00BBFF8):
 *   board_data_load(.., st)  stock 0x17B48  parse, then CAU mode-4 reg 0x29
 *   board_parse(st)          stock 0x15F38  returns 0 when the data was used
 *   bd_rec_walk(x, off)      stock 0x15C82  linked list of records (8-byte
 *                                           header: type, length, next)
 *   bd_hdr(x, off, *first, st)  stock 0x15E9C  board header (0x40 bytes at
 *                                           0x1CA88): first record, chains
 *   bd_cal_load(x, off, len, st) stock 0x15DD2 board-specific calibration
 *                                           block (id st[0xF4]) into 0x1C5D0
 *   bd_mac_set(lo, hi)       stock 0x15F0A  MAC address registers, default
 *                                           when blank
 *   bd_defaults()            stock 0x15F2A
 *   bd_x29_get(i, *v)        stock 0x17B04
 *   bd_x29_apply(i)          stock 0x17B1C
 * Board-data state bytes at 0x18A8C: +0 valid, +1/+2 5 GHz / 2.4 GHz records
 * seen, +3 flags, +4 chain count, +5 cal block valid, +6 host copy.
 */
#include "os.h"

#define BD	0x18A8Cu
#define MAGIC	0x38333058u
#define HDR	0x1CA88u
#define CAL	0x1C5D0u

u32 bd_rec_walk(u32 x, u32 off)
{
	u32 h[2], ok = 1, r;

	while (off != 0xFFFFFFFF) {
		bd_read(x, h, off, 8);
		if (h[0] == 0xFFFFFFFF || h[1] < off + (h[0] >> 16))
			break;
		switch (h[0] & 0xFF) {
		case 0x0E:
		case 0x25:
			ok = rec_band2g(x, off);
			REG8(BD + 2) |= ok;
			break;
		case 0x31:
			ok = rec_rates2g(x, off);
			REG8(BD + 2) |= ok;
			break;
		case 0x0F:
			ok = rec_band5g(x, off);
			REG8(BD + 1) |= ok;
			break;
		case 0x32:
			ok = rec_rates5g(x, off);
			REG8(BD + 1) |= ok;
			break;
		case 0x10: ok = rec_subband_rates(x, off); break;
		case 0x1F:
		case 0x2F: ok = rec_type_2f(x, off); break;
		case 0x20:
		case 0x30: ok = rec_type_30(x, off); break;
		case 0x2A: ok = rec_type_2a(x, off); break;
		case 0x34: ok = rec_type_34(x, off); break;
		case 0x35: ok = rec_type_35(x, off); break;
		case 0x3A: ok = rec_type_3a(x, off); break;
		case 0x3B: ok = rec_type_3b(x, off); break;
		case 0x3D: ok = rec_type_3d(x, off); break;
		case 0x3F: ok = rec_type_3f(x, off); break;
		case 0x41: ok = rec_type_41(x, off); break;
		case 0x42: ok = rec_type_42(x, off); break;
		}
		off = h[1];
		if (!ok)
			break;
	}
	r = ok ? 0 : 1;
	return r;
}

u32 bd_hdr(u32 x, u32 off, u32 *first, void *st)
{
	const u8 *h = (const u8 *)HDR;
	u32 m, k;

	bd_read(x, (u32 *)HDR, off, 0x40);
	if (!bd_csum_ok(h, 0x40))
		return 1;
	if (h[0] == 0xD)
		ST32(st, 0xF4) = h[0x10];
	else if (h[0] != 0xC)
		return 1;
	*first = *(const u32 *)(h + 4);
	m = h[0x12] & 0xF;
	if (m == 0xF)
		return 0;
	REG8(BD + 4) = 0;
	for (k = 0; k < 4; k++)
		REG8(BD + 4) = REG8(BD + 4) + ((m & (1u << k)) ? 1 : 0);
	return 0;
}

u32 bd_cal_load(u32 x, u32 off, u32 len, void *st)
{
	u8 *c = (u8 *)CAL;
	u32 sum, i, n, k, pos, sel = 0, at = 0;

	(void)len;
	bd_read(x, (u32 *)CAL, off, 0x4B8);
	if (c[0] != 2)
		return 2;
	sum = (c[2] + 2 + c[3]) & 0xFF;
	pos = off + 4;
	for (i = 0; i < c[3]; i++) {
		n = c[5] | (u32)c[6] << 8;
		for (k = 0; k < n; k++)
			sum = (sum + c[4 + k]) & 0xFF;
		if (c[4] == ST32(st, 0xF4)) {
			sel = c[7];
			at = pos;
		}
		pos += n;
		bd_read(x, (u32 *)(CAL + 4), pos, 0x4B4);
	}
	if (!at || sel >= 0x3C)
		return 0;
	bd_read(x, (u32 *)(CAL + 4), at, 0x4B4);
	if (((1 - sum) & 0xFF) != c[1])
		return 0;
	REG8(BD + 5) = 1;
	k = ST32(st, 0xF4);
	if (k != 0x10 && k != 0x20 && k != 0x30)
		REG8(BD + 5) = 0;
	return 0;
}

void bd_mac_set(u32 lo, u32 hi)
{
	if ((lo == 0xFFFFFFFF && (hi & 0xFFFF) == 0xFFFF) || ((hi & 0xFFFF) | lo) == 0) {
		lo = 0x2435000;
		hi = 0x1FE;
	}
	MAC(0x528) = lo;
	MAC(0x52C) = hi;
}

u32 bd_defaults(void)
{
	bd_mac_set(0, 0);
	return 0;
}

u32 bd_x29_get(u32 i, u8 *v)
{
	u8 t;

	if (!bdt_b1_get(i, &t))
		return 0;
	*v = t;
	return 1;
}

void bd_x29_apply(u32 i)
{
	u32 w = 0;
	u8 *v = (u8 *)&w;

	if (!REG8(BD))
		return;
	if (!bd_x29_get(i, v))
		w = 0xA0;
	cau_write_m4(0x29, v[0]);
}

u32 board_parse(void *st)
{
	u32 lo, hi, magic, ptr, cal, cal_len, first, r;

	bdt_clear_all();
	os_memclr((void *)HDR, 0x40);
	lo = eeprom_word(0xC);
	hi = eeprom_word(0x10);
	if ((lo == 0xFFFFFFFF && (hi & 0xFFFF) == 0xFFFF) || ((hi & 0xFFFF) | lo) == 0) {
		lo = 0x2435000;
		hi = REG32(CLOCK_US) & 0xFFFF;
	}
	ST16(st, 0x1E) = lo;
	ST16(st, 0x20) = lo >> 16;
	ST16(st, 0x22) = hi;
	magic = eeprom_word(0);
	ptr = eeprom_word(0x4C);
	cal = eeprom_word(0x2C);
	cal_len = eeprom_word(0x28) & 0xFFFF;
	if (magic != MAGIC && REG32(0xC00BBFF8) == MAGIC)
		REG8(BD + 6) = 1;
	if (REG8(BD + 6)) {
		ptr = 0;
	} else if (magic != MAGIC || ptr == 0xFFFFFFFF) {
		REG8(BD) = 0;
		return bd_defaults();
	}
	REG8(BD) = 1;
	r = eeprom_word(ptr) & 0xFF;
	if (r != 0xC && r != 0xD && !REG8(BD + 6))
		return bd_defaults();
	REG8(BD + 1) = 0;
	REG8(BD + 2) = 0;
	first = 0xFFFFFFFF;	/* stock walks from an uninitialised stack word when
				 * the header is rejected; here: an empty list */
	r = bd_hdr(0, ptr, &first, st);
	r |= bd_rec_walk(0, first);
	if (cal && cal != 0xFFFFFFFF)
		r = bd_cal_load(0, cal, cal_len, st) | r;
	return r;
}

u32 board_data_load(u32 a, u32 b, u32 c, u32 d, void *st)
{
	(void)a;
	(void)b;
	(void)c;
	(void)d;
	if (!board_parse(st))
		bd_x29_apply(0);
	return 0;
}
