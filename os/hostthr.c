/* hostthr.c - host command thread, open-source.
 *   host_tick(x)    stock 0x2AAC  1 s tick: activity LED mode, uptime count; on
 *                   the timer path raise the TX event and reclaim the RX
 *                   buffers every fourth tick
 *   host_thread()   stock 0x2AF6  thread 2 loop (RTOS queue 0, mask 0xFF7F):
 *                   tick, host commands (hc_dispatch), BA retransmit queues
 *   thr2_wake()     stock 0x2BF8  wake thread 2
 */
#include "os.h"

#define G       0x18AFCu

void host_tick(u32 x)
{
	if (H(G + 8) && W(G + 56)) {
		if (W(G + 72)) {
			led_mode1();
			W(G + 72) = 0;
		} else {
			led_mode2();
		}
	} else {
		led_off();
	}
	W(G + 68) += 1;
	if (!x) {
		u32 c;

		rom_q_91e(3, 64, 0, 0);
		c = B(G + 5);
		B(G + 5) = c + 1;
		if (c > 3) {
			rx_buf_reclaim();
			B(G + 5) = 0;
		}
	}
}

void host_thread(void)
{
	u32 m;

	mac_c14_magic();
	mac_radio_en(0);
	ROM_MEMCLR(STA_RATES, 0x9500);
	m = msg_take(0xBBF);
	if (m) {
		W(G + 48) = W(m + 4);
		W(m) = 0;
	}
	rtos_timer_start(W(G + 48), 100, 100);
	for (;;) {
		/* while a Block-Ack is awaited the thread does not sleep, but it still takes the
		 * commands of the host */
		u32 e = softba_poll() ? rtos_q_poll(0, 0xFF7F) : rtos_q_recv(0, 0xFF7F, 1);

		if (!e)
			continue;
		if (e & 0x1000)
			host_tick(0);
		if (e & 2)
			hc_dispatch();
		if (e & 0x100) {
			volatile u32 q;

			while (!rtos_ev_get(0, (u32)&q))
				if (q < 8)
					ba_rtx_run(q);
		}
		if (e & 0x8000)
			W(0x18C68) = 0;
	}
}

u32 thr2_wake(void)
{
	return thr_wake(2);
}
