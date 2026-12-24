/* cau_chain.c - per-chain CAU calibration slots, open-source.
 *   cau_slot_set(i, chain, v)     stock 0xED68  slot i (0..0x12) of chain
 *                                 1/2/4/8 <- v[0..2] (10-bit pair + byte)
 *   cau_slot_add(i, chain, d)     stock 0xEEE4  slot byte i += d
 * Both open the window with CAU 0x11 = 0x23 and close it with 3.
 *   cau_tbl_load(p)       stock 0x105C2 (reg, value) u16 pairs to the CAU regfile
 *                                       0xA0004000 until 0xFF / 0xFF
 *   cau_m4_bic(a, m)   stock 0x12210  CAU bus mode 4 register &= ~m
 */
#include "os.h"

static u32 chain_base(u32 chain)
{
	switch (chain) {
	case 1: return 0x100;
	case 2: return 0x200;
	case 4: return 0x300;
	case 8: return 0x400;
	default: return 0;
	}
}

void cau_slot_set(u32 i, u32 chain, const volatile u16 *v)
{
	u32 b, a;

	if (i > 0x12 || chain > 8 || !(b = chain_base(chain)))
		return;
	cau_write(0x11, 0x23);
	cau_write(b | (i << 2), v[2] & 0xFF);
	cau_write((1 + (i << 2)) | b, (v[0] >> 2) & 0xFF);
	cau_write((2 + (i << 2)) | b, (v[1] >> 2) & 0xFF);
	a = (3 + (i << 2)) | b;
	cau_write(a, (cau_read(a) & 0xCC) | (v[0] & 3) | ((v[1] & 3) << 4));
	cau_write(0x11, 3);
}

void cau_slot_add(u32 i, u32 chain, u32 d)
{
	u32 b, a;

	if (i > 0x12 || chain > 8 || !(b = chain_base(chain)))
		return;
	cau_write(0x11, 0x23);
	a = b | (i << 2);
	cau_write(a, (cau_read(a) + d) & 0xFF);
	cau_write(0x11, 3);
}

void cau_tbl_load(const volatile u16 *p)
{
	for (;;) {
		u32 a = p[0], v = p[1];

		p += 2;
		if (a == 0xFF && v == 0xFF)
			return;
		REG32(0xA0004000 + 4 * a) = v;
	}
}

void cau_m4_bic(u32 a, u32 m)
{
	cau_write_m4(a, cau_read_m4(a) & ~m);
}

/* stock 0x121C8: CAU bus mode 4 register |= m (8 bits) */
void cau_m4_orr(u32 a, u32 m)
{
	cau_write_m4(a, (cau_read_m4(a) | m) & 0xFF);
}
