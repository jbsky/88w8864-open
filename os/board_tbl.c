/* board_tbl.c - 88W8864 board-data tables (stock 0x17260-0x17A5E), open-source.
 *
 * The board data parser (stock 0x15F38) and the radio code keep per-band /
 * per-rate calibration and power data in DTCM tables, each with a "valid"
 * bitmap next to it.  Generic accessors (stock):
 *   tb_*  byte pair, valid byte at +2                     0x17260 0x1727C 0x17298
 *   ta_*  u16 [7][4 sets][4]: +i*32+set*8+k*2, valid +0xE0+set  0x1729E 0x172CC
 *   tw_*  u16 [7][set]: +i*8+set*2, valid +0x38+set       0x172FA 0x17322
 *   tl_*  u32 [7][set]: +i*16+set*4, valid +0x70+set      0x17356 0x1737E
 *   tq_*  8 B [7][set]: +i*32+set*8, valid +0xE0+set      0x173AC 0x173DA
 * and table-specific setters, getters and clears (bdt_<table>_set, _get, _clr).
 * Every setter returns 1, or 0 when the index is out of range.
 */
#include "os.h"

#define U16(a)	(*(volatile u16 *)(a))
#define U32(a)	(*(volatile u32 *)(a))

u32 tb_set(u32 t, u32 i, const u8 *v)
{
	if (i >= 2)
		return 0;
	REG8(t + 2) |= 1u << i;
	REG8(t + i) = *v;
	return 1;
}

u32 tb_get(u32 t, u32 i, u8 *v)
{
	if (i >= 2 || !(REG8(t + 2) & (1u << i)))
		return 0;
	*v = REG8(t + i);
	return 1;
}

void tb_clr(u32 t)
{
	os_memclr((void *)t, 3);
}

u32 ta_set(u32 t, u32 i, const u16 *v, u32 set, u32 k)
{
	if (i >= 7)
		return 0;
	REG8(t + set + 0xE0) |= 1u << i;
	U16(t + i * 32 + set * 8 + k * 2) = *v;
	return 1;
}

u32 ta_get(u32 t, u32 i, u16 *v, u32 set, u32 k)
{
	if (i >= 7 || !(REG8(t + set + 0xE0) & (1u << i)))
		return 0;
	*v = U16(t + i * 32 + set * 8 + k * 2);
	return 1;
}

u32 tw_set(u32 t, u32 i, const u16 *v, u32 set)
{
	if (i >= 7)
		return 0;
	REG8(t + set + 0x38) |= 1u << i;
	U16(t + i * 8 + set * 2) = *v;
	return 1;
}

u32 tw_get(u32 t, u32 i, u16 *v, u32 set)
{
	if (i >= 7 || !(REG8(t + set + 0x38) & (1u << i)))
		return 0;
	*v = U16(t + i * 8 + set * 2);
	return 1;
}

u32 tl_set(u32 t, u32 i, const u32 *v, u32 set)
{
	if (i >= 7)
		return 0;
	REG8(t + set + 0x70) |= 1u << i;
	U32(t + i * 16 + set * 4) = *v;
	return 1;
}

u32 tl_get(u32 t, u32 i, u32 *v, u32 set)
{
	if (i >= 7 || !(REG8(t + set + 0x70) & (1u << i)))
		return 0;
	*v = U32(t + i * 16 + set * 4);
	return 1;
}

u32 tq_set(u32 t, u32 i, const void *src, u32 set)
{
	if (i >= 7)
		return 0;
	REG8(t + set + 0xE0) |= 1u << i;
	os_memcpy((void *)(t + i * 32 + set * 8), src, 8);
	return 1;
}

u32 tq_get(u32 t, u32 i, void *dst, u32 set)
{
	if (i >= 7 || !(REG8(t + set + 0xE0) & (1u << i)))
		return 0;
	os_memcpy(dst, (const void *)(t + i * 32 + set * 8), 8);
	return 1;
}

/* table-specific wrappers */
#define T_B0	0x18AD7u
#define T_B1	0x18AD4u
#define T_W0	0x1CBC8u
#define T_A0	(0x1CBC8u + 0x3C)
#define T_W1	0x1CCE8u
#define T_L1	(0x1CCE8u + 0x3C)
#define T_Q1	(0x1CCE8u + 0xB0)
#define T_E	0x1D0E8u
#define T_F0	(0x1D0E8u + 0xFC)
#define T_F1	0x1D4A4u
#define T_H0	0x1DF6Cu
#define T_H1	0x1E10Cu
#define T_K	0x1DE44u

u32 bdt_b0_set(u32 i, const u8 *v) { return tb_set(T_B0, i & 0xFF, v); }
u32 bdt_b0_get(u32 i, u8 *v) { return tb_get(T_B0, i & 0xFF, v); }
void bdt_b0_clr(void) { os_memclr((void *)T_B0, 3); }
u32 bdt_b1_set(u32 i, const u8 *v) { return tb_set(T_B1, i & 0xFF, v); }
u32 bdt_b1_get(u32 i, u8 *v) { return tb_get(T_B1, i & 0xFF, v); }
void bdt_b1_clr(void) { os_memclr((void *)T_B1, 3); }
u32 bdt_w0_set(u32 i, const u16 *v, u32 set) { return tw_set(T_W0, i, v, set); }
u32 bdt_w0_get(u32 i, u16 *v, u32 set) { return tw_get(T_W0, i, v, set); }
void bdt_w0_clr(void) { os_memclr((void *)T_W0, 0x3C); }
u32 bdt_a0_set(u32 i, const u16 *v, u32 set, u32 k) { return ta_set(T_A0, i, v, set, k); }
u32 bdt_a0_get(u32 i, u16 *v, u32 set, u32 k) { return ta_get(T_A0, i, v, set, k); }
void bdt_a0_clr(void) { os_memclr((void *)T_A0, 0xE4); }
u32 bdt_w1_set(u32 i, const u16 *v, u32 set) { return tw_set(T_W1, i, v, set); }
u32 bdt_w1_get(u32 i, u16 *v, u32 set) { return tw_get(T_W1, i, v, set); }
void bdt_w1_clr(void) { os_memclr((void *)T_W1, 0x3C); }
u32 bdt_l1_set(u32 i, const u32 *v, u32 set) { return tl_set(T_L1, i, v, set); }
u32 bdt_l1_get(u32 i, u32 *v, u32 set) { return tl_get(T_L1, i, v, set); }
void bdt_l1_clr(void) { os_memclr((void *)T_L1, 0x74); }
u32 bdt_q1_set(u32 i, const void *s, u32 set) { return tq_set(T_Q1, i, s, set); }
u32 bdt_q1_get(u32 i, void *d, u32 set) { return tq_get(T_Q1, i, d, set); }
void bdt_q1_clr(void) { os_memclr((void *)T_Q1, 0xE4); }

/* 0x174F2: frequency range i (22 bytes) of set */
u32 bdt_range_set(u32 i, const void *src, u32 set)
{
	if (i >= 7)
		return 0;
	REG8(BOARD_RANGES + set + 0x268) |= 1u << i;
	os_memcpy((void *)(BOARD_RANGES + 88 * i + 22 * set), src, 22);
	return 1;
}

void bdt_range_clr(void) { os_memclr((void *)BOARD_RANGES, 0x26C); }

/* 0x1757A / 0x175B0: u16 [7][4][k], valid bits per (i, k) */
u32 bdt_e_set(u32 i, u32 j, u32 k, const u16 *v)
{
	if (i >= 7 || j >= 4)
		return 0;
	REG8(T_E + i * 4 + k + 0xE0) |= 1u << j;
	U16(T_E + i * 32 + j * 8 + k * 2) = *v;
	return 1;
}

u32 bdt_e_get(u32 i, u32 j, u32 k, u16 *v)
{
	if (i >= 7 || j >= 4 || !(REG8(T_E + i * 4 + k + 0xE0) & (1u << j)))
		return 0;
	*v = U16(T_E + i * 32 + j * 8 + k * 2);
	return 1;
}

void bdt_e_clr(void) { os_memclr((void *)T_E, 0xFC); }

/* 0x175EE / 0x176BA: u32 [band i][21 rates][j], band set sel 0 (2 bands) or
 * 1 (7 bands), valid bits per (i, j) word, rate index k - 4 */
static u32 f_base(u32 i, u32 sel, u32 *vm)
{
	if (sel == 0) {
		if (i >= 2)
			return 0;
		*vm = T_F0 + i * 16 + 0x2A0;
		return T_F0;
	}
	if (sel != 1 || i >= 7)
		return 0;
	*vm = T_F1 + i * 16 + 0x930;
	return T_F1;
}

u32 bdt_rate_set(u32 i, u32 sel, u32 k, u32 j, const u32 *v)
{
	u32 r = (k - 4) & 0xFF, vm, b;

	if (sel == 0 ? i >= 2 : (sel != 1 || i >= 7))
		return 0;
	if (r >= 21)
		return 0;
	b = f_base(i, sel, &vm);
	U32(vm + j * 4) |= 1u << (k - 4);
	U32(b + (21 * i + r) * 16 + j * 4) = *v;
	return 1;
}

u32 bdt_rate0_set(u32 i, u32 sel, u32 j, const u32 *v)
{
	u32 vm, b;

	if (sel == 0 ? i >= 2 : (sel != 1 || i >= 7))
		return 0;
	b = f_base(i, sel, &vm);
	U32(vm + j * 4) |= 1;
	U32(b + 21 * i * 16 + j * 4) = *v;
	return 1;
}

u32 bdt_rate_get(u32 i, u32 sel, u32 k, u32 j, u32 *v)
{
	u32 r = (k - 4) & 0xFF, vm, b;

	if (sel == 0 ? i >= 2 : (sel != 1 || i >= 7))
		return 0;
	if (r >= 21)
		return 0;
	b = f_base(i, sel, &vm);
	if (!(U32(vm + j * 4) & (1u << (k - 4))))
		return 0;
	*v = U32(b + (21 * i + r) * 16 + j * 4);
	return 1;
}

u32 bdt_rate0_get(u32 i, u32 sel, u32 j, u32 *v)
{
	u32 vm, b;

	if (sel == 0 ? i >= 2 : (sel != 1 || i >= 7))
		return 0;
	b = f_base(i, sel, &vm);
	if (!(U32(vm + j * 4) & 1))
		return 0;
	*v = U32(b + 21 * i * 16 + j * 4);
	return 1;
}

void bdt_rate_clr(void)
{
	os_memclr((void *)T_F0, 0x2C0);
	os_memclr((void *)T_F1, 0x9A0);
}

/* 0x1778E / 0x1782C: u16 [band i][4 j][6 m][k], valid byte bits per (i, j, k) */
static u32 h_base(u32 i, u32 sel, u32 j, u32 m, u32 *vb, u32 k)
{
	if (sel == 0) {
		if (i >= 2 || j >= 4 || m >= 6)
			return 0;
		*vb = T_H0 + i * 16 + j * 4 + k + 0x180;
		return T_H0;
	}
	if (sel != 1 || i >= 7 || j >= 4 || m >= 6)
		return 0;
	*vb = T_H1 + i * 16 + j * 4 + k + 0x540;
	return T_H1;
}

u32 bdt_h_set(u32 i, u32 sel, u32 j, u32 m, u32 k, const u16 *v)
{
	u32 vb, b = h_base(i, sel, j, m, &vb, k);

	if (!b)
		return 0;
	REG8(vb) |= 1u << m;
	U16(b + 3 * i * 64 + 3 * j * 16 + m * 8 + k * 2) = *v;
	return 1;
}

u32 bdt_h_get(u32 i, u32 sel, u32 j, u32 m, u32 k, u16 *v)
{
	u32 vb, b = h_base(i, sel, j, m, &vb, k);

	if (!b || !(REG8(vb) & (1u << m)))
		return 0;
	*v = U16(b + 3 * i * 64 + 3 * j * 16 + m * 8 + k * 2);
	return 1;
}

void bdt_h_clr(void)
{
	os_memclr((void *)T_H0, 0x1A0);
	os_memclr((void *)T_H1, 0x5B0);
}

/* 0x178BA / 0x1794A: 3 x u16 + 1 u16 per (band i, j), sel 0/1 */
u32 bdt_k_set(u32 i, u32 sel, u32 j, const u16 *v3, u32 x)
{
	u32 p, q;

	if (sel == 0) {
		if (i >= 2)
			return 0;
		REG8(T_K + j + 0x30) |= 1u << i;
		p = T_K + 12 * j + 6 * i;
		q = T_K + 4 * j + 2 * i + 0x34;
	} else {
		if (sel != 1 || i >= 7)
			return 0;
		REG8(T_K + 0x44 + j + 0xA8) |= 1u << i;
		p = T_K + 0x44 + 42 * j + 6 * i;
		q = T_K + 0x44 + 14 * j + 2 * i + 0xAC;
	}
	U16(p) = v3[0];
	U16(p + 2) = v3[1];
	U16(p + 4) = v3[2];
	U16(q) = x;
	return 1;
}

u32 bdt_k_get(u32 i, u32 sel, u32 j, u16 *v3, u16 *x)
{
	u32 p, q;

	if (sel == 0) {
		if (i >= 2 || !(REG8(T_K + j + 0x30) & (1u << i)))
			return 0;
		p = T_K + 12 * j + 6 * i;
		q = T_K + 4 * j + 2 * i + 0x34;
	} else {
		if (sel != 1 || i >= 7 || !(REG8(T_K + 0x44 + j + 0xA8) & (1u << i)))
			return 0;
		p = T_K + 0x44 + 42 * j + 6 * i;
		q = T_K + 0x44 + 14 * j + 2 * i + 0xAC;
	}
	v3[0] = U16(p);
	v3[1] = U16(p + 2);
	v3[2] = U16(p + 4);
	*x = U16(q);
	return 1;
}

/* 0x179D8: 8 limit bytes of entry i (read back by pwr_lim_get) */
u32 bdt_limit_set(u32 i, const u8 *s)
{
	u32 k;

	if (i >= 7)
		return 0;
	REG8(BOARD_LIMITS + 0x38) |= 1u << i;
	for (k = 0; k < 8; k++)
		REG8(BOARD_LIMITS + 8 * i + k) = s[k];
	return 1;
}

/* 0x17A5E: clear every board-data table */
void bdt_clear_all(void)
{
	bdt_b0_clr();
	bdt_b1_clr();
	bdt_w0_clr();
	bdt_a0_clr();
	bdt_w1_clr();
	bdt_l1_clr();
	bdt_q1_clr();
	bdt_range_clr();
	bdt_e_clr();
	bdt_rate_clr();
	bdt_h_clr();
}
