/* board_src.c - 88W8864 board-data sources and helpers, open-source.
 *
 *   irq_save() / irq_restore()   stock 0x868 / 0x88C  nested IRQ-off sections
 *                                (boot ROM 0xFFFF3E5C / 0xFFFF3E6C; depth and
 *                                saved states shared with stock: 0x18714,
 *                                0x1C418)
 *   dma_copy(ch, dst, src, len, flag)  stock 0xEFD2  memory-to-memory DMA
 *                                (0x8000E800 + 4*ch), ch 2 under irq_save
 *   host_word(off)               stock 0x1604C  32-bit word of the host board
 *                                data (host address at SQRAM 0xC00BBFF0)
 *   eeprom_word(addr)            stock 0xE594   32-bit big-endian word of the
 *                                serial EEPROM, through the CAU serial port
 *   bd_read(x, dst, off, len)    stock 0x14A82  len bytes of board data at off
 *                                (host data when [0x18A92], else EEPROM)
 *   bd_csum_ok(p, n)             stock 0x14A60  byte sum == 1
 *   bd_set_idx(band, i)          stock 0x14B44
 *   bd_interp(y0, y1, x0, x1, x) stock 0x14ADE  linear interpolation (ROM sdiv)
 */
#include "os.h"

#define IRQ_SAVED	0x1C418u

void irq_save(void)
{
	u32 d = REG32(IRQ_DEPTH), s;

	if (d >= 8) {
		REG32(IRQ_DEPTH + 4) += 1;
		return;
	}
	s = ROM_IRQ_OFF();
	d = REG32(IRQ_DEPTH);
	REG32(IRQ_SAVED + 4 * d) = s;
	REG32(IRQ_DEPTH) = d + 1;
}

void irq_restore(void)
{
	u32 d = REG32(IRQ_DEPTH);

	if (d > 8) {
		REG32(IRQ_DEPTH + 8) += 1;
		return;
	}
	if (!d) {
		REG32(IRQ_DEPTH + 12) += 1;
		return;
	}
	REG32(IRQ_DEPTH) = --d;
	ROM_IRQ_SET(REG32(IRQ_SAVED + 4 * d));
}

void dma_copy(u32 ch, u32 dst, u32 src, u32 len, u32 flag)
{
	u32 b = 0x8000E000u + 4 * ch;

	if (ch == 2)
		irq_save();
	REG32(b + 0x810) = src;
	REG32(b + 0x820) = dst;
	REG32(b + 0x800) = len;
	__asm__ volatile(".inst.w 0xf3bf8f4f" ::: "memory");	/* dsb sy */
	REG32(b + 0x840) = 0x841300 | flag << 24;
	while (!(REG32(b + 0x8A0) & 1))
		;
	REG32(b + 0x8A0) = 0;
	if (ch == 2)
		irq_restore();
}

u32 host_word(u32 off)
{
	dma_copy(2, 0xC00BBFF4, REG32(0xC00BBFF0) + off, 4, 1);
	return REG32(0xC00BBFF4);
}

u32 eeprom_word(u32 addr)
{
	u32 sp, a, b, c, d;

	cau_mode(3);
	sp = REG32(0x187AC);
	REG32(0xB0000208) = ((sp << 6) + 0xC0) | 0x402;
	REG32(0xB0000224) = 3;
	if (sp == 3)
		REG32(0xB0000224) = (addr >> 16) & 0xFF;
	REG32(0xB0000224) = (addr >> 8) & 0xFF;
	REG32(0xB0000224) = addr & 0xFF;
	a = REG32(0xB0000224) & 0xFF;
	b = REG32(0xB0000224);
	b = (b & 0xFF) | a << 8;
	c = REG32(0xB0000224);
	d = REG32(0xB0000224);
	c = (c & 0xFF) | b << 8;
	d = (d & 0xFF) | c << 8;
	{
		u32 n = 10000;

		do
			n--;
		while ((REG32(0xB0000208) & 0x400) && n);
	}
	cau_wait();
	return d;
}

u32 bd_read(u32 x, u32 *dst, u32 off, u32 len)
{
	u32 k, w, a;

	(void)x;
	for (k = 0; k < len; k += 4) {
		a = off + k;
		if (REG8(0x18A92)) {
			w = host_word(a) << 24;
			w += (host_word(a) & 0xFF00) << 8;
			w += (host_word(a) & 0xFF0000) >> 8;
			w += host_word(a) >> 24;
		} else {
			w = eeprom_word(a);
		}
		*dst++ = w;
	}
	return 1;
}

u32 bd_csum_ok(const u8 *p, u32 n)
{
	const u8 *e = p + n;
	u32 s = 0;

	while (p < e)
		s = (s + *p++) & 0xFF;
	return s == 1;
}

u32 bd_set_idx(u32 band, u32 i)
{
	return ((band == 1 ? 2 : 0) + i) & 0xFF;
}

s32 bd_interp(s32 y0, s32 y1, s32 x0, s32 x1, s32 x)
{
	s32 q;

	if (y0 == y1 || x == x0)
		return y0;
	if (x == x1)
		return y1;
	q = (s16)(((s16)(y1 - y0) * (s16)(x - x0)) << 3);
	q = (s16)ROM_SDIV(q, (s16)(x1 - x0));
	q = (s16)(q < 0 ? q - 4 : q + 4);
	return (s16)(y0 + (q >> 3));
}
