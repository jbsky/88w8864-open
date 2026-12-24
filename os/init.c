/* init.c - firmware start-up, idle thread, thread creation, open-source.
 *   fw_init(x)         stock 0x660   kernel data (0x18714..), RTOS area fill,
 *                      system init, first event registration
 *   cb_c2h()           stock 0x60C   event callback: CPU-to-host mask bit 0 off,
 *                      ROM 0xFFFF3D6C
 *   sys_init()         stock 0x55A   memory map, radio state, radio boot, LED,
 *                      events, message pool, the four threads, host DMA channels
 *   radio_state_init() stock 0x4DA   radio state 0x1E758 defaults, rate table,
 *                      station lists
 *   sta_lists_init()   stock 0x7CB6  free / used station lists, 64 entries
 *   peer_pool_init()   stock 0x7C50  peer buffer pool 0xC000305C
 *   ev_nop_all()       stock 0x6E02  call the empty handler once per event
 *   idle_thread()      stock 0x5418  thread 1 ("Idle"): pool levels, TSF timer
 *                      keep-alive, watchdog 0xA468
 *   thr3_create()      stock 0x50A8  TX buffer pools 0x18BFC / 0xC0003000, the
 *                      TX thread ("MAC Tx"), prefill / release of 157 buffers
 *   thr1_wake / thr4_wake  stock 0x54AC / 0x6DA0
 * The thread entries / names stay the stock addresses (the entry stubs lead to
 * the open code; the names are kept stock data).
 * pool_init copies the caller's r1 top byte into each buffer's reference
 * count; the stock passes a stale register there, and every buffer is
 * allocated (count = 1) before any use, so the value is not observable.
 *   thr1_create()       stock 0x548C   create thread 1 (stock entry 0x5419, name 0x54D4)
 *   thr2_create()         stock 0x2B70  clear slot 0, create thread 2 (entry 0x2AF7,
 *                                       name 0x2BE8); on success contention windows,
 *                                       byte pool 0, MAC context init
 *   thr4_create()           stock 0x6D74   clear slot 2, create thread 4 (entry
 *                                          0x6AC9, name 0x6DC4); else ring init
 */
#include "os.h"

#define ROM_3D6C        ((u32 (*)(void))0xFFFF3D6C)		/* ARM state */

u32 cb_c2h(void)
{
	W(0x90009024) &= ~1u;
	ROM_3D6C();
	return 1;
}

void peer_pool_init(void)
{
	W(0x18D58) = pool_init(0xC000305C, 0);
}

void sta_lists_init(void)
{
	u32 i;

	dl_init((volatile u32 *)0x201EC);
	dl_init((volatile u32 *)(0x201EC + 12));
	for (i = 0; i < 64; i++) {
		u32 e = STA_TABLE + 276 * i;

		W(0x20204 + 4 * i) = 0;
		W(e) = 0;
		W(e + 4) = 0;
		W(e + 8) = 0;
		W(e + 12) = 0;
		B(e + 22) = 0;
		B(e + 23) = 1;
		B(e + 157) = 0;
		B(e + 29) = i;
		W(e + 16) = 0;
		H(e + 20) = 0;
		list_push((void *)0x201EC, (void *)e);
	}
	peer_tbl_init();
	peer_pool_init();
}

void radio_state_init(void)
{
	bss_tbl_init();
	ROM_MEMCLR(RADIO_STATE, 472);
	os_memclr((void *)0xC00030D0, 5);
	os_memclr((void *)0xC00030D5, 5);
	os_memclr((void *)0xC0003086, 3);
	os_memclr((void *)0xC00030E0, 7);
	os_memclr((void *)0xC00B2C7A, 125);
	W(SOFTAP_MODE) = 1;
	W(RADIO_STATE) = 0;
	W(CUR_BAND) = 0;
	W(CUR_CHANNEL) = 6;
	W(CUR_WIDTH) = 0;
	W(RADIO_STATE + 236) = 1;
	B(PREAMBLE_SHORT) = 0;
	W(RADIO_STATE + 80) = 2;
	W(RADIO_STATE + 52) = 0;
	W(RADIO_STATE + 56) = 1;
	W(RADIO_STATE + 60) = 1;
	W(RADIO_STATE + 252) = 0;
	W(RADIO_STATE + 76) = 3;
	W(RADIO_STATE + 348) = 6;
	W(RADIO_STATE + 352) = 1;
	W(RADIO_STATE + 468) = 0;
	rt_tbl_init();
	sta_lists_init();
}

void ev_nop_all(void)
{
	u32 i, k = 0;

	for (i = 0; i < 18; i++)
		if (W(EVENT_STATE + 36 + 8 * i)) {
			irq_nop();
			k++;
		}
}

u32 thr1_wake(void)
{
	return thr_wake(1);
}

u32 thr4_wake(void)
{
	return thr_wake(4);
}

u32 thr3_create(void)
{
	u32 G = DATA_PATH, i, p;

	slot_clr(3);
	p = pool_init(0x18BFC, 0);
	W(G + 104) = p;
	W(G + 96) = pool_free_cnt(p);
	p = pool_init(0xC0003000, W(G + 104) + 0x3FFFFFFF);
	W(G + 108) = p;
	W(G + 92) = pool_free_cnt(p);
	if (rtos_thread_create(3, 0x4E0F, 0, 0x53F8, 1000, 5))
		return 1;
	for (i = 0; i < 126; i++)
		W(0xC0004F6C + 4 * i) = buf_alloc(W(G + 104));
	for (; i < 157; i++)
		W(0xC0004F6C + 4 * i) = buf_alloc(W(G + 108));
	for (i = 0; i < 157; i++)
		buf_free(W(0xC0004F6C + 4 * i));
	for (i = 0; i < 8; i++) {
		B(0x18BF2 + i) = 0;
		W(0xC0005CF0 + 4 * i) = 0;
	}
	return 0;
}

void sys_init(void)
{
	pool_range(0xC0000000, 0xD0000000);
	radio_state_init();
	if (radio_boot((void *)RADIO_STATE) == 1) {
		volatile u8 a[4], b[4];

		bw_pair(a, b);
		rt_ant_mask(a[0]);
		W(RADIO_STATE + 244) = cfg_1ca98();
		led_init();
		ev_register_all();
		ev_nop_all();
	}
	msg_pool_init();
	thr2_create();
	thr3_create();
	thr4_create();
	thr1_create();
	thr1_wake();
	thr4_wake();
	thr2_wake();
	thr3_wake();
	W(0x90008008) |= 0x500;
	dma_ch_en(2, 1);
	dma_ch_en(3, 1);
}

void fw_init(u32 x)
{
	W(IRQ_DEPTH + 32) = 0;
	W(IRQ_DEPTH + 16) = x;
	W(IRQ_DEPTH + 20) = 0x1B14C;
	W(IRQ_DEPTH + 28) = 0x1B14C + 3620;
	os_aeabi_memset((void *)0x1B14C, 3560, 0xEF);
	sys_init();
	rtos_ev_register(W(IRQ_DEPTH + 32), 4, W(IRQ_DEPTH + 32), 0x60D, 0);
	W(IRQ_DEPTH + 32) += 1;
}

void idle_thread(void)
{
	for (;;) {
		rom_6024(2);
		W(0x18BC4) = pool_free_cnt(W(TX_POOL_LARGE));
		W(0x18BC0) = pool_free_cnt(W(TX_POOL_SMALL));
		if (W(0xC0003058)) {
			MAC(0x614) = 1;
			MAC(0x628) = 1;
			MAC(0x62C) = 0;
			MAC(0x640) = 0x188;
		}
		W(0x19018) += 1;
		if (W(0x18754) == 1)
			cb_nop();
		MAC(0x468) = 30;
	}
}

u32 thr1_create(void)
{
	return rtos_thread_create(1, 0x5419, 0, 0x54D4, 0x230, 30) ? 1 : 0;
}

u32 thr2_create(void)
{
	slot_clr(0);
	if (rtos_thread_create(2, 0x2AF7, 0, 0x2BE8, 1000, 9))
		return 1;
	mac_cw_init();
	REG8(0x18AFC + 4) = 1;
	REG32(0x18AFC + 24) = rtos_bytepool_init(0);
	mac_ctx_init();
	return 0;
}

u32 thr4_create(void)
{
	slot_clr(2);
	if (rtos_thread_create(4, 0x6AC9, 0, 0x6DC4, 1000, 2))
		return 1;
	ring_init();
	return 0;
}
