/* rtos.c - ROM queue, pool and thread services, open-source.
 * The ROM routines (Thumb, 0xFFFF....) are not part of the image.
 *   rtos_bytepool_init(id)         stock 0x077A  pool 0x1BF34 (once; 0x97 if
 *                                                already, 0x98 bad id)
 *   rtos_q_send(q, msg)            stock 0x08B4  queue q (0..4), 32-byte slots
 *   rtos_q_recv(q, a, b)           stock 0x0934  queue q (0..5), wait forever;
 *                                                message or 0
 */
#include "os.h"

#define ROM_Q8F4        ((u32 (*)(u32, u32, u32, u32))0xFFFF6D81)

#define ROM_Q8DE        ((u32 (*)(u32, u32, u32, u32))0xFFFF6D11)

#define ROM_Q91E        ((u32 (*)(u32, u32, u32, u32))0xFFFF68E9)

#define K_POOL_CREATE   ((u32 (*)(u32, u32, u32, u32, u32, u32))0xFFFF6A89)
#define K_Q_SEND        ((u32 (*)(u32, u32, u32, u32))0xFFFF6C69)
#define K_Q_RECV        ((u32 (*)(u32, u32, u32, u32 *, u32))0xFFFF6879)
#define POOL_PTR        (*(volatile u32 *)(IRQ_DEPTH + 0x18))
#define POOL_NEXT       (*(volatile u32 *)(IRQ_DEPTH + 0x1C))

u32 rtos_bytepool_init(u32 id)
{
	if (id)
		return 0x98;
	if (POOL_PTR)
		return 0x97;
	if (K_POOL_CREATE(0x1BF34, 0, 1, POOL_NEXT, 0xC8, 0x3C))
		return 1;
	POOL_PTR = 0x1BF34;
	POOL_NEXT += 0xC8;
	return 0;
}

u32 rtos_q_send(u32 q, u32 msg)
{
	if (q >= 5)
		return q;
	return K_Q_SEND(0x1C0F8 + 32 * q, 0, msg, 0x20);
}

u32 rtos_q_recv(u32 q, u32 a, u32 b)
{
	u32 out;

	if (q >= 6)
		return 0;
	if (K_Q_RECV(0x1C198 + 40 * q, a, b, &out, 0xFFFFFFFF))
		return 0;
	return out;
}

/* not in the stock: the bits of a that queue q holds now, 0 if none; they are taken */
u32 rtos_q_poll(u32 q, u32 a)
{
	u32 out;

	if (K_Q_RECV(0x1C198 + 40 * q, a, 1, &out, 0))
		return 0;
	return out & a;
}

u32 rom_q_91e(u32 i, u32 b, u32 c, u32 d)
{
	(void)c;
	if (i >= 6)
		return i;
	return ROM_Q91E(0x1C198 + 40 * i, b, 0, d);
}

u32 rom_q_8de(u32 i, u32 b, u32 c, u32 d)
{
	(void)b;
	if (i >= 5)
		return i;
	return ROM_Q8DE(0x1C0F8 + 32 * i, 0xFFFFFFFF, c, d);
}

u32 rom_q_8f4(u32 i, u32 b, u32 c, u32 d)
{
	(void)b;
	if (i >= 5)
		return i;
	return ROM_Q8F4(0x1C0F8 + 32 * i, 0x1C0F8, c, d);	/* r1 = the base, as stock */
}
