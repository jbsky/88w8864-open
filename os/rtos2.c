/* rtos2.c - more boot ROM kernel wrappers, open-source.
 *   rtos_timer_register(idx, x, y)        stock 0xA66
 *   rtos_timer_start(idx, ticks, resched) stock 0xAAE
 */
#include "os.h"

#define TM_SLOT         0x1C3C8u                         /* [4] timer control blocks */
#define K_TIMER_CREATE  ((u32 (*)(u32, u32, u32, u32, u32, u32, u32, u32))0xFFFF70A9)
#define K_TIMER_CHANGE  ((u32 (*)(u32, u32, u32))0xFFFF7075)
#define K_TIMER_ACT     ((u32 (*)(u32))0xFFFF705D)

/* stock 0xA66: timer idx: TCB 0x1C318 + 44 idx, record 0x1C3D8 + 16 idx, expiry
 * callback stock 0xA5C with the record as input */
u32 rtos_timer_register(u32 idx, u32 x, u32 y)
{
	u32 tcb, r;

	if (idx >= 4)
		return 0x98;
	if (REG32(TM_SLOT + 4 * idx))
		return 0x97;
	tcb = 0x1C318 + 44 * idx;
	REG32(TM_SLOT + 4 * idx) = tcb;
	r = 0x1C3D8 + 16 * idx;
	REG32(r + 8) = x;
	REG32(r + 12) = y;
	REG32(r) = idx;
	REG32(r + 4) = 0;
	REG32(tcb + 0x10) = 0xA5D;
	REG32(tcb + 0x14) = r;
	return 0;
}

/* stock 0xAAE: (re)start timer idx: first time create + auto-activate, then change +
 * activate.  Returns what the stock leaves in r0. */
u32 rtos_timer_start(u32 idx, u32 ticks, u32 resched)
{
	u32 r, t;

	if (idx >= 4)
		return idx;
	r = 0x1C3D8 + 16 * idx;
	if (!REG32(r + 4)) {
		t = REG32(TM_SLOT + 4 * idx);
		if (!K_TIMER_CREATE(t, 0, REG32(t + 0x10), REG32(t + 0x14), ticks, resched, 1, 0x2C))
			REG32(r + 4) = 1;
		return ticks;
	}
	K_TIMER_CHANGE(REG32(TM_SLOT + 4 * idx), ticks, resched);
	return K_TIMER_ACT(REG32(TM_SLOT + 4 * idx));
}
