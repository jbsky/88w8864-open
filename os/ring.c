/* ring.c - host DMA descriptor rings, open-source.
 * Ring struct: +0x08 / +0x0C buffer words for a normal / the last slot,
 * +0x10 slot count, +0x14 base, +0x18 current slot, +0x1C write index
 * (bytes, bit 12 = wrap), +0x20 read index.  Descriptor word 0 bit 31 =
 * owned by DMA, bit 21 / bit 0 = done, bit 20 = end.
 *   ring_reclaim(r)          stock 0x63C2  re-arm slots up to the read
 *                                          index; 1 if a done slot is met
 *   ring_fill(r)             stock 0x56DE  re-arm until an end slot (at
 *                                          most count + 1)
 *   peer_tbl_init()          stock 0x7C5E  65 x 92-byte entries at
 *                                          SQRAM 0xC00AB7F8
 *   rx_desc_peek()         stock 0x123AC  fetch the next RX descriptor by DMA,
 *                                         0 if none / empty / busy
 */
#include "os.h"

#define R(o)            (*(volatile u32 *)((u32)r + (o)))

/* re-arm the slot at p; returns the next descriptor address */
static inline __attribute__((always_inline)) u32 rearm(void *r, u32 p, u32 *idx)
{
	if (R(0x10) - 1 == *idx) {
		REG32(p) = 0x80000000u | (R(0x0C) << 4);
		R(0x1C) = 0x1000 & ~R(0x1C);
		*idx = 0;
		return R(0x14);
	}
	REG32(p) = 0x80000000u | (R(0x08) << 4);
	R(0x1C) = (R(0x1C) + 8) & 0x1FFF;
	(*idx)++;
	return p + 8;
}

u32 ring_reclaim(void *r)
{
	u32 idx = (R(0x1C) >> 3) & 0x1FF, p, d, a, b, done = 0;

	R(0x18) = idx;
	p = R(0x14) + 8 * idx;
	for (;;) {
		a = R(0x1C);
		b = R(0x20);
		if ((a & 0xFFF) == (b & 0xFFF) && (a & 0x1000) != (b & 0x1000))
			break;
		d = REG32(p);
		if ((d & (1u << 21)) && (d & 1)) {
			done = 1;
			break;
		}
		p = rearm(r, p, &idx);
	}
	R(0x18) = idx;
	return done;
}

void ring_fill(void *r)
{
	u32 idx = R(0x18), p = R(0x14) + 8 * idx, n = 0, end;

	do {
		end = REG32(p) & 0x100000;
		p = rearm(r, p, &idx);
		if (end)
			return;
		n++;
	} while (R(0x10) >= n);
}

void peer_tbl_init(void)
{
	u32 k, i;

	for (k = 0; k <= 0x40; k++) {
		u32 e = PEER_QUEUES + 92 * k;

		REG32(e) = 0;
		*(volatile u16 *)(e + 4) = 0;
		REG32(e + 8) = 0;
		REG32(e + 0xC) = 0;
		*(volatile u16 *)(e + 0x16) = 0;
		REG32(e + 0x10) = 0;
		REG32(e + 0x48) = 0;
		for (i = 0; i < 5; i++) {
			REG32(e + 0x18 + 4 * i) = 0;
			REG32(e + 0x2C + 4 * i) = 0;
			REG8(e + 0x4C + i) = 0;
		}
		*(volatile u16 *)(e + 6) = 1;
		*(volatile u16 *)(e + 0x14) = 0;
		REG8(e + 0x58) = 0;
		REG8(e + 0x59) = 0;
		REG32(e + 0x54) = 0;
		*(volatile u16 *)(e + 0x5A) = 0;
	}
}

u32 rx_desc_peek(void)
{
	u32 x = W(0xC0002004), d = 0xC0002520;

	if (!x || x == 0xFFFFFFFF)
		return 0;
	dma_xfer(3, d, x, 32, 1);
	if (!W(d + 8) || W(d + 8) == 0xFFFFFFFF || REG8(d + 31))
		return 0;
	return d;
}
