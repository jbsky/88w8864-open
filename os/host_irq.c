/* host_irq.c - small handlers, open-source.
 *   irq_nop()          stock 0x860   empty interrupt handler
 *   cb_nop()           stock 0x533C  empty callback
 *   rf_fault_reset()   stock 0xBAC   regfile 3 = 0xFF, MAC soft reset
 *   txpool_free()      stock 0x5162  free buffers of the TX pool
 *   thr3_wake()        stock 0x516C  wake RTOS thread 3 (thr_wake, stock 0x720)
 *   timer_start2(..)   stock 0x73AE  = rtos_timer_start
 *   host_irq()         stock 0x7258  host doorbell causes (0x80000C1C): TX
 *                      event, CPU-to-host ack, command, firmware re-entry, timer
 *   host_irq_ack()     stock 0x72B2  host_irq, then re-enable (0x90008008 bit 8)
 */
#include "os.h"

#define ROM_THR_WAKE    ((u32 (*)(u32))0xFFFF6FC1)

void irq_nop(void)
{
}

void cb_nop(void)
{
}

void rf_fault_reset(void)
{
	rf_wr(3, 0xFF);
	mac_soft_reset();
}

u32 txpool_free(void)
{
	return pool_free_cnt(REG32(TX_POOL_LARGE));
}

u32 thr_wake(u32 i)
{
	if (i >= 6)
		return i;
	return ROM_THR_WAKE(REG32(0x1B134 + 4 * i));
}

u32 thr3_wake(void)
{
	return thr_wake(3);
}

u32 timer_start2(u32 idx, u32 ticks, u32 resched)
{
	return rtos_timer_start(idx, ticks, resched);
}

void host_irq(void)
{
	u32 v = REG32(0x80000C1C);

	REG32(0x80000C1C) = 0;
	if (v & 1) {
		REG32(0x80000C20) &= ~1u;
		rom_q_91e(3, 1, 0, 0);
	}
	if (v & 16)
		hif_c2c_set(2);
	if (v & 2)
		rom_q_91e(0, 2, 0, 0);
	if (v & 0x8000)
		fw_reenter();
	if (v & 4)
		rom_q_91e(0, 0x4000, 0, 0);
}

void host_irq_ack(void)
{
	host_irq();
	REG32(0x90008008) |= 0x100;
}
