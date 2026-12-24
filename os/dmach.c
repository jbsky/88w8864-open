/* dmach.c - host DMA channels, open-source.
 *   dma_ch_cfg(ch, mode, addr)     stock 0x12530  channel ch base address and
 *                                                 4-bit mode (| 0xA) at 0x90009010
 *   dma_ch_en(ch, on)              stock 0x12586  enable bit (0x90008008 bit ch+4,
 *                                                 0x90009028 bit ch)
 *   dma_wait_ack(ch)        stock 0xEFBC   wait for DMA channel ch done, ack it
 *   dma_ch_off(ch)      stock 0x1255E  host DMA channel ch: clear its nibble, ack, IRQs off
 *   dma_start(ch, src)    stock 0xF040  DMA channel ch: source, barrier, start,
 *                                       wait done, ack
 */
#include "os.h"

void dma_ch_cfg(u32 ch, u32 mode, u32 addr)
{
	u32 s = ch << 2, x;

	irq_save();
	x = REG32(0x90009010);
	REG32(0x90009000 + s) = addr;
	x = (x & ~(0xFu << s)) | ((mode | 0xA) << s);
	REG32(0x90009010) = x;
	irq_restore();
}

void dma_ch_en(u32 ch, u32 on)
{
	u32 m0 = 1u << (ch + 4), m1 = 1u << ch, y;

	irq_save();
	y = REG32(0x90008000 + 8);
	if (on) {
		REG32(0x90008008) = y | m0;
		REG32(0x90009028) |= m1;
	} else {
		REG32(0x90008008) = y & ~m0;
		REG32(0x90009028) &= ~m1;
	}
	irq_restore();
}

void dma_wait_ack(u32 ch)
{
	u32 a = 0x8000E8A0 + 4 * ch;

	while (!(REG32(a) & 1))
		;
	REG32(a) = 0;
}

void dma_ch_off(u32 ch)
{
	irq_save();
	REG32(0x90009010) &= ~(0xFu << (4 * ch));
	REG32(0x90009024) = ~(1u << ch);
	irq_restore();
}

u32 dma_start(u32 ch, u32 src)
{
	u32 a = 0x8000E000 + 4 * ch;

	REG32(a + 0x830) = src;
	os_dsb();
	REG32(a + 0x840) = 0x841D00;
	while (!(REG32(a + 0x8A0) & 1))
		;
	REG32(a + 0x8A0) = 0;
	return 0;
}
