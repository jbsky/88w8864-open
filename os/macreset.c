/* macreset.c - MAC ring re-sync and soft reset, open-source.
 *   rings_sync()    stock 0x5636  re-align the four host ring indexes with the
 *                   MAC (0xA3F0 / 0xA410 >> 16, 0xA420, 0xA418, wrap bit 0x1000),
 *                   mirrored at 0xC00A9314..
 *   mac_soft_reset() stock 0x5690 radio off, counter, busy waits (same loops as
 *                   stock), ring re-sync and re-init, defaults, radio on
 */
#include "os.h"

#define A       0x8000A39Cu
#define R       (RX_RINGS + 28)

static u32 ix(u32 v)
{
	return (0x1000 & ~v) | (v & 0xFFF);
}

u32 rings_sync(void)
{
	u32 v;

	v = REG32(A + 84) >> 16;
	REG32(R + 4) = v;
	REG32(R) = ix(v);
	REG32(A - 12) = ix(v);
	v = REG32(A + 116) >> 16;
	REG32(R + 40) = v;
	REG32(R + 36) = ix(v);
	REG32(A + 4) = ix(v);
	v = REG32(A + 132);
	REG32(R + 112) = v;
	REG32(R + 108) = ix(v);
	REG32(A + 12) = ix(v);
	v = REG32(A + 124);
	REG32(R + 76) = v;
	REG32(R + 72) = ix(v);
	REG32(A + 8) = ix(v);
	return A;
}

void mac_soft_reset(void)
{
	irq_save();
	REG32(0xC0003048) += 1;
	mac_radio_en(0);
	mac_e80_b2(0);
	__asm__ volatile("mov.w r0, #2000\n1: subs r0, r0, #1\n bcs 1b" ::: "r0", "cc");
	rings_sync();
	mac_a800_4();
	__asm__ volatile("mov.w r0, #1000\n1: subs r0, r0, #1\n bcs 1b" ::: "r0", "cc");
	ring_init();
	mac_a510_def();
	mac_radio_en(1);
	mac_e80_b2(1);
	irq_restore();
}
