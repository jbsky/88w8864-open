/* bufpool.c - buffer pool init and TX queue flush, open-source.
 *   pool_init(pool, r1)   stock 0x7938  carve the pool's memory (base +28, count
 *                         +20, size +26) into 16-aligned buffers, each with a
 *                         16-byte header (magic 0x78563412, 0x90 0xA0 0, refcount
 *                         byte = the caller's r1 >> 24 as stock, pool, next);
 *                         mailbox error 7 if the base is outside 0x18D48..0x18D4C
 *   txq_flush(q)          stock 0x136A0 release every frame of TX queue q and reset
 *                         the queue (enabled, empty)
 */
#include "os.h"

u32 pool_init(u32 pool, u32 r1)
{
	u32 h[4], b, p, stride, n, prev;

	ptr_bad(pool);
	b = REG32(pool + 28);
	REG32(pool + 16) = b;
	p = (b + 15) & ~15u;
	*(volatile u16 *)(pool + 22) = *(volatile u16 *)(pool + 20);
	if (p < REG32(0x18D48) || p > REG32(0x18D4C)) {
		mbox_wait(7);
		return 0;
	}
	h[0] = 0x78563412;
	h[1] = 0x00A090 | (r1 & 0xFF000000);
	h[2] = pool;
	h[3] = 0;
	stride = (*(volatile u16 *)(pool + 26) + 32) & ~15u;
	os_memcpy((void *)p, h, 16);
	for (n = *(volatile u16 *)(pool + 20) - 1; n--; ) {
		prev = p;
		p += stride;
		os_memcpy((void *)p, h, 16);
		REG32(p + 12) = prev;
	}
	REG32(pool + 16) = p;
	return pool;
}

void txq_flush(u32 q)
{
	u32 t = BA_STREAMS + 1336 * q, s;

	irq_save();
	for (s = REG32(t + 0x500); s; s = REG32(s + 4)) {
		u32 p;

		REG8(t + 0x520) -= 1;
		REG32(s + 12) = 0;
		p = REG32(s);
		if ((u32)(*(volatile u16 *)(p + 88) - 8) < 4) {
			REG32(0x18B94) += 1;
			continue;
		}
		REG32(p + 84) = 0;
		*(volatile u16 *)(REG32(s) + 88) = 9;
		REG8(REG32(s) + 94) = 0;
		rx_stat_log((volatile u8 *)REG32(s));
		buf_free(REG32(s));
	}
	REG32(t + 0x504) = 0;
	REG32(t + 0x500) = 0;
	REG8(t + 0x526) = 1;
	REG8(t + 0x51E) = 0;
	REG32(t + 0x514) = 0;
	REG32(t + 0x510) = 0;
	irq_restore();
}
