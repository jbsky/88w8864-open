/* rtos3.c - boot ROM kernel wrappers used by the application-define hook, open-source.
 *   rtos_ev_register(idx, ev, b, c, d)                       stock 0x622
 *   rtos_thread_create(idx, entry, input, name, size, prio)  stock 0x69E
 *   rtos_ev_get(a, b)   stock 0x7EA    \ ROM event-group calls on the 0x1872C group
 *   rtos_ev_set(a, b)   stock 0x802    / (a != 0: return 1 without calling)
 *   slot_clr(i)         stock 0x906    zero 40-byte slot i < 6 of 0x1C198 (ROM memset)
 */
#include "os.h"

#define ROM_MEMSET      ((u32 (*)(u32, u32, u32))0xFFFF67D5)

#define ROM_EV_SET      ((u32 (*)(u32, u32, u32))0xFFFF6C1D)

#define ROM_EV_GET      ((u32 (*)(u32, u32, u32))0xFFFF6BE9)

#define EV_SLOT         0x1C098u                         /* [6] registered handler records */
#define TH_SLOT         (0x1B14C - 0x18)                 /* [6] created threads */
#define K_THREAD_CREATE ((u32 (*)(u32, u32, u32, u32, u32, u32, u32, u32, u32, u32, u32))0xFFFF6DB1)

/* stock 0x622: record (a, b, c, d) for event source idx and map event ev to it */
u32 rtos_ev_register(u32 idx, u32 ev, u32 b, u32 c, u32 d)
{
	u32 e;

	if (idx >= 6 || ev >= 0x12)
		return 0x98;
	if (REG32(EV_SLOT + 4 * idx))
		return 0x97;
	e = EV_SLOT - 0x60 + 16 * idx;
	REG32(EV_SLOT + 4 * idx) = e;
	REG32(e) = ev;
	REG32(e + 4) = b;
	REG32(e + 8) = c;
	REG32(e + 12) = d;
	REG32(EV_SLOT + 24 + 4 * ev) = idx;
	REG32(IRQ_DEPTH + 0x20) += 1;
	return 0;
}

/* stock 0x69E: thread idx (TCB 0x1AD14 + 176 idx), stack carved from the pool */
u32 rtos_thread_create(u32 idx, u32 entry, u32 input, u32 name, u32 size, u32 prio)
{
	u32 tcb;

	if (idx >= 6)
		return 0x98;
	if (REG32(TH_SLOT + 4 * idx))
		return 0x97;
	tcb = 0x1AD14 + 176 * idx;
	if (K_THREAD_CREATE(tcb, name, entry, input, REG32(IRQ_DEPTH + 0x14), size, prio, prio, 2, 0, 0xB0))
		return 1;
	REG32(IRQ_DEPTH + 0x14) += size;
	REG32(TH_SLOT + 4 * idx) = tcb;
	return 0;
}

u32 rtos_ev_get(u32 a, u32 b)
{
	if (a)
		return 1;
	return ROM_EV_GET(REG32(IRQ_DEPTH + 24), b, 0) ? 1 : 0;
}

u32 rtos_ev_set(u32 a, u32 b)
{
	if (a)
		return 1;
	return ROM_EV_SET(REG32(IRQ_DEPTH + 24), b, 0) ? 1 : 0;
}

u32 slot_clr(u32 i)
{
	if (i >= 6)
		return i;
	return ROM_MEMSET(0x1C198 + 40 * i, 0, 40);
}
