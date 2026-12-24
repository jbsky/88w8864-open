/* buf_alloc.c - buffer pools, open-source.
 *   buf_alloc(pool)       stock 0x79CC  take a buffer (refcount 1), low-water mark
 *   pool_free_cnt(pool)   stock 0x7B1A  free buffers of a pool (0 if bad pointer)
 *   buf_ref(p)            stock 0x7AA6  step a buffer's state counter; past 4 it
 *                                       drops a reference (last: back to the pool)
 *   buf_alloc2(pool)       stock 0x7A0A   buffer from a pool, no IRQ lock
 *   buf_alloc_len(a,q,c,n) stock 0x2C5C   buffer from the small / large pool
 *   buf_hdr(p)        stock 0x7A3A  header of pool buffer p (magic 0x78563412 at
 *                                   p - 16, SQRAM range); 0 + mailbox error 4 / 5
 *   ptr_bad(p)        stock 0x7B2C  1 (+ mailbox error 3) unless p is in SQRAM or
 *                                   below 0x40000
 *   buf_free(p)       stock 0x7A60  drop a reference to buffer p; the last one
 *                                   returns it to its pool's free list
 *   pool_range(a, b)   stock 0x7924   pool memory range 0x18D48 / 0x18D4C
 */
#include "os.h"

u32 buf_alloc(u32 pool)
{
	u32 n, h = 0;

	ptr_bad(pool);
	irq_save();
	n = *(volatile u16 *)(pool + 22);
	if (n) {
		n = (n - 1) & 0xFFFF;
		*(volatile u16 *)(pool + 22) = n;
		if (n < *(volatile u16 *)(pool + 24))
			*(volatile u16 *)(pool + 24) = n;
		h = REG32(pool + 16);
		REG32(pool + 16) = REG32(h + 12);
		REG8(h + 7) = 1;
		REG8(h + 6) = 1;
	}
	irq_restore();
	return h ? h + 16 : 0;
}

u32 pool_free_cnt(u32 pool)
{
	if (ptr_bad(pool))
		return 0;
	return *(volatile u16 *)(pool + 22);
}

u32 buf_ref(u32 p)
{
	u32 h = buf_hdr(p), c, pool;

	if (!h)
		return 1;
	c = REG8(h + 6);
	pool = REG32(h + 8);
	if (!c)
		return 1;
	REG8(h + 6) = c + 1;
	if (c <= 4)
		return 1;
	REG8(h + 7) = (REG8(h + 7) - 1) & 0xFF;
	if (!REG8(h + 7)) {
		REG8(h + 6) = 0;
		REG32(h + 12) = REG32(pool + 16);
		REG32(pool + 16) = h;
		*(volatile u16 *)(pool + 22) += 1;
	}
	return 0;
}

u32 buf_alloc2(u32 pool)
{
	u32 n, h;

	ptr_bad(pool);
	n = H(pool + 22);
	if (!n)
		return 0;
	n = (n - 1) & 0xFFFF;
	H(pool + 22) = n;
	if (n < H(pool + 24))
		H(pool + 24) = n;
	h = W(pool + 16);
	W(pool + 16) = W(h + 12);
	REG8(h + 7) = 1;
	REG8(h + 6) = 1;
	return h ? h + 16 : 0;
}

u32 buf_alloc_len(u32 a, u32 q, u32 c, u32 n)
{
	(void)a, (void)c;
	return buf_alloc2(q > 3 || n > 1700 ? W(TX_POOL_LARGE) : W(TX_POOL_SMALL));
}

u32 buf_hdr(u32 p)
{
	u32 h = p - 16;

	if (REG32(h) != 0x78563412) {
		mbox_wait(4);
		return 0;
	}
	if (h + 0x3FFFFFFF < 0xBFFFF)
		return h;
	mbox_wait(5);
	return 0;
}

u32 ptr_bad(u32 p)
{
	if (p + 0x3FFFFFFF < 0xBFFFF || p < 0x40000)
		return 0;
	mbox_wait(3);
	return 1;
}

u32 buf_free(u32 p)
{
	u32 h = buf_hdr(p), pool;

	if (!h) {
		mbox_wait(1);
		return 1;
	}
	pool = REG32(h + 8);
	if (ptr_bad(pool))
		return 1;
	irq_save();
	REG8(h + 7) = (REG8(h + 7) - 1) & 0xFF;
	if (!REG8(h + 7)) {
		REG8(h + 6) = 0;
		REG32(h + 12) = REG32(pool + 16);
		REG32(pool + 16) = h;
		*(volatile u16 *)(pool + 22) += 1;
	}
	irq_restore();
	return 0;
}

void pool_range(u32 a, u32 b)
{
	REG32(0x18D48) = a;
	REG32(0x18D4C) = b;
}
