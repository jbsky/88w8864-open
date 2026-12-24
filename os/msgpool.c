/* msgpool.c - message pool init, open-source.
 *   msg_pool_init()    stock 0x731C   4-node list at SQRAM 0xC00A9388, then posts
 *                                     message 1 to queue 1
 *   msg_take(x)           stock 0x736C  take a message buffer from the free list at
 *                                       0xC00A93C8 under the queue mutex, arm its timer
 */
#include "os.h"

#define X       0xC00A9388u
#define MQ(o)    REG32(X + (o))

u32 msg_pool_init(void)
{
	u32 i;

	MQ(4) = 0;
	MQ(8) = X + 0x40;
	MQ(0xC) = X + 0x10;
	for (i = 1; i < 3; i++) {
		REG32(X + 16 * i + 4) = i;
		REG32(X + 16 * i + 8) = X + 16 * i - 0x10;
		REG32(X + 16 * i + 0xC) = X + 16 * i + 0x10;
	}
	MQ(0x34) = 3;
	MQ(0x38) = X + 0x20;
	MQ(0x3C) = X + 0x50;
	MQ(0x48) = 0;
	MQ(0x4C) = X;
	MQ(0x58) = X + 0x30;
	MQ(0x5C) = 0;
	return rtos_q_send(1, 1);
}

u32 msg_take(u32 x)
{
	u32 l = 0xC00A93C8, b;

	rom_q_8de(1, 0, 0, 0);
	b = REG32(l + 12);
	if (b == l + 16) {
		rom_q_8f4(1, 0, 0, 0);
		return 0;
	}
	REG32(l + 12) = REG32(b + 12);
	REG32(REG32(b + 12) + 8) = l;
	REG32(b + 8) = 0;
	REG32(b + 12) = 0;
	rom_q_8f4(1, 0, 0, 0);
	rtos_timer_register(REG32(b + 4), x, b);
	return b;
}
