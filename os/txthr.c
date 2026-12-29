/* txthr.c - TX thread and its helpers, open-source.
 *   ant_stat_tick()   stock 0x43BE  per station in state 3 (0x1C474): over four
 *       rounds accumulate the per-antenna TX / retry counters (MAC 0xA54 /
 *       0xA58 per chain for the two first slots, the station's own counters
 *       otherwise), then pick the antenna with the lowest retry ratio.
 *   tx_pick_q()       stock 0x33E4  round-robin pick of the next pending
 *       host TX queue (0x18B64 + 194 flags, cursor +2, 20 slots, sticky +3)
 *   hdma_start(ch, a)  stock 0xF066  host DMA channel start (0x8000E830 / 840)
 *   txq_drain_hw(q)   stock 0x10440 release the frames left in MAC queue q
 *   txq_flush_q(q)    stock 0x4C70  release the buffers tagged with queue q
 *   ba_age_tick()     stock 0x4B70  BA window ageing, ADDBA (re)start
 *   tx_ps_dispatch(e) stock 0x4C54  timer event: BA ageing / antenna stats
 *   txq_stop_tick()   stock 0x4D5A  stop / flush the queues marked for it
 *   rom_6024          stock 0x756   tail jump into the boot ROM
 *   qnull_send(sta, tid, eosp, ack) stock 0x45A2  QoS Null frame to a
 *       station (to / from DS by MAC 0x380, rate word from the station's HT
 *       mode, antenna count), submitted on the station's queue
 *   ndpa_send(sta)    stock 0x48F4  VHT NDP announcement (sounding) to a
 *       station
 *   tx_evt(e)         stock 0x424E  TX events: completions, TX engine hang
 *       watchdog (wait up to 5000 x 4000 spins for MAC 0x890 idle, else
 *       reclaim, rewind the MAC queue pointers and re-arm the TSF timer)
 *   tx_thread()       stock 0x4E0E  TX thread loop (RTOS queue 3): queue
 *       stop / flush, completions, timers, then drain the host TX DMA chains
 *       (two halves at 0xC00051E0, swapped while the next one is fetched),
 *       turning each host descriptor into a frame (tx_from_host), encrypting
 *       and submitting it
 */
#include "os.h"

#define SL      0x1C474u

void ant_stat_tick(void)
{
	u32 p;

	mq_reset();
	while (mq_pop(&p) == 1) {
		u32 v, i, idx, k, best;

		if (!H(p + 10) || B(SL) != 3)
			continue;
		v = B(SL + 8);
		if (v == 0) {
			H(p + 166) = 0;
			B(p + 164) = 0;
			(void)MAC(0xA54);
			(void)MAC(0xA58);
			(void)MAC(0xB54);
			(void)MAC(0xB58);
			for (k = 0; k < 4; k++) {
				H(p + 174 + 2 * k) = 0;
				H(p + 182 + 2 * k) = 0;
			}
			H(p + 166) = 0;
			H(p + 172) = 0;
			H(p + 170) = 0;
			H(p + 168) = 0;
			continue;
		}
		if (v != 1)
			continue;
		for (i = 0; i < 6; i++) {
			u32 a;

			if (os_memcmp((const volatile u8 *)(0xC0005D10 + 7 * i), (const volatile u8 *)p, 6))
				continue;
			idx = B(p + 164);
			if (i < 2) {
				u32 r = MAC_REGS + (i << 8);

				H(p + 174 + 2 * idx) = H(p + 174 + 2 * idx) + W(r + 0xA54);
				a = W(r + 0xA58);
			} else {
				H(p + 174 + 2 * idx) = H(p + 168) + H(p + 174 + 2 * idx);
				a = H(p + 170);
			}
			idx = B(p + 164);
			H(p + 182 + 2 * idx) = a + H(p + 182 + 2 * idx);
		}
		idx = B(p + 164);
		if (!H(p + 174 + 2 * idx)) {
			H(p + 174 + 2 * idx) = H(p + 166);
			idx = B(p + 164);
			H(p + 182 + 2 * idx) = H(p + 172) + H(p + 182 + 2 * idx);
		}
		H(p + 166) = 0;
		H(p + 172) = 0;
		H(p + 170) = 0;
		H(p + 168) = 0;
		idx = B(p + 164);
		W(0x1C438 + 4 * idx) = H(p + 174 + 2 * idx);
		idx = B(p + 164);
		W(0x1C448 + 4 * idx) = H(p + 182 + 2 * idx);
		idx = (B(p + 164) + 1) & 0xFF;
		B(p + 164) = idx;
		if (idx <= 3)
			continue;
		B(SL + 8) = 2;
		B(SL + 16) = 1;
		best = 100;
		for (k = 0; k < 4; k++)
			if (H(p + 174 + 2 * k) < 5)
				goto done;
		for (k = 0; k < 4; k++) {
			u32 a = H(p + 174 + 2 * k), b = H(p + 182 + 2 * k), q;

			if (a < b || a == b)
				q = 0;
			else
				q = ROM_UDIV((a - b) * 100, a);
			W(0x1C458 + 4 * k) = q;
			if (q < best) {
				best = q;
				B(p + 190) = k;
			}
		}
done:
		W(0x18738 + 12) = B(p + 190);
	}
	if (!B(SL + 8))
		B(SL + 8) = 1;
}

__asm__(".section .text.rom_6024,\"ax\",%progbits\n"
	".global rom_6024\n.thumb_func\nrom_6024:\n"
	"    ldr ip, =0xFFFF6025\n    bx ip\n    .ltorg\n.text\n");

u32 tx_pick_q(void)
{
	u32 G = DATA_PATH, r0 = B(G + 2), r4 = G + 194, t;

	if (B(G + 3)) {
		B(G + 3) = 0;
		return 0;
	}
	while (r0) {
		if (B(r4 + r0 - 1) && B(G + 2) == r0) {
			t = (B(G + 2) - 1) & 0xFF;
			B(G + 2) = t;
			if (!t)
				B(G + 2) = 20;
			if (r0 > 4)
				B(r4 + r0 - 1) = 0;
			B(G + 3) = r0 == 1;
			return r0;
		}
		t = (B(G + 2) - 1) & 0xFF;
		B(G + 2) = t;
		if (!t)
			B(G + 2) = 20;
		r0 = (r0 - 1) & 0xFF;
	}
	return 0;
}

void hdma_start(u32 ch, u32 a)
{
	u32 r = 0x8000E000 + 4 * ch;

	W(r + 0x830) = a;
	os_dsb();
	W(r + 0x840) = 0x841D00;
}

void txq_drain_hw(u32 q)
{
	u32 r4 = W(W(TXQ_READ + 4 * q)), r5 = W(W(TXQ_WRITE + 4 * q));

	while ((r4 << 23) != (r5 << 23)) {
		u32 v = W((q << 9) | ((r4 & 0xFF) << 1) | W(MAC_REGS));

		if (v + 0x40000000 <= 0xC0000) {
			B(v + 94) = 0;
			H(v + 88) = 10;
			buf_free(v);
		} else {
			mbox_wait(11);
		}
		r4 = (r4 + 2) & 0x1FF;
	}
}

void txq_flush_q(u32 q)
{
	u32 i;

	irq_save();
	for (i = 0; i < 157; i++) {
		u32 v = W(0xC0004F6C + 4 * i);

		if (v + 0x40000000 <= 0xC0000 && H(v + 88) == q) {
			B(v + 94) = 0;
			H(v + 88) = 8;
			buf_free(v);
		}
	}
	irq_restore();
}

void ba_age_tick(void)
{
	u32 p;

	irq_save();
	mq_reset();
	while (mq_pop(&p) == 1) {
		u32 t, w, x, m;

		if (!H(p + 10))
			continue;
		for (t = 0; t < 8; t++) {
			if (B(p + 228 + t)) {
				u32 n = H(p + 236 + 2 * t);

				H(p + 236 + 2 * t) = n + 1;
				if (n > 150) {
					mac_254_clr(B(p + 228 + t) >> 4);
					B(p + 228 + t) = 0;
					H(p + 236 + 2 * t) = 0;
				}
			}
		}
		w = ld32u(p + 42);
		if (W(p + 192))
			continue;
		x = ((B(p + 34) >> 3) & 1) | (w & 0x1000);
		if (!x)
			continue;
		if (B(0x1C468)) {
			m = W(0x18738 + 4);
			if (m == 1)
				qnull_send(p, B(0x1C469), 0, B(0x1C46C));
			else if (m == 2)
				ndpa_send(p);
			continue;
		}
		if (W(0x18738 + 4))
			continue;
		if (w & 0x1000)
			ndpa_send(p);
		else if (ld16u(p + 35) & 0x180)
			qnull_send(p, 3, 0, 0);
		else if (B(p + 35) & 0x60)
			qnull_send(p, 2, 0, 0);
	}
	irq_restore();
}

u32 tx_ps_dispatch(u32 e)
{
	if (e & 2) {
		ba_age_tick();
		return 1;
	}
	if (e & 8) {
		ant_stat_tick();
		return 1;
	}
	return 0;
}

void txq_stop_tick(void)
{
	u32 q, r5 = 0, FB = 0x18BF2;

	softba_tick();

	for (q = 0; q < 8; q++) {
		u32 c;

		if (!B(0x18B48 + q))
			continue;
		if (B(FB + q))
			r5 = 0;
		c = B(0x18B58 + q);
		B(0x18B58 + q) = c + 1;
		if (c <= r5)
			continue;
		irq_save();
		mac_254_set_wait(q);
		ba_flush(q);
		if ((s32)q > 3) {
			txq_drain_hw(q);
			mac_ofs_sync(q);
			W(0x2DE58 + 4 * q) = W(MAC_REGS + 8 * q + 64);
			tx_done();
			txq_flush_q(q);
			if (B(FB + q)) {
				MAC(4 * q + 688) = W(0xC0005CF0 + 4 * q);
				B(FB + q) = 0;
			}
		}
		mac_254_clr(q);
		B(0x18B58 + q) = 0;
		B(0x18B48 + q) = 0;
		if (tid_queue(q) == W(DATA_PATH + 72))
			W(DATA_PATH + 64) = 0;
		irq_restore();
	}
}

#define HP(o)   H(W(b + 4) + (o))

static void sta_addr_cache(void)	/* MAC 0x530 / 0x534 / 0x528 / 0x52C -> 0x18748.. */
{
	W(0x18738 + 16) = MAC(0x530);
	H(0x18738 + 20) = MAC(0x534);
	if (!W(0x18738 + 8)) {
		u32 v = MAC(0x528);

		H(0x18738 + 22) = v;
		H(0x18738 + 24) = v >> 16;
		H(0x18738 + 26) = MAC(0x52C);
	}
}

u32 qnull_send(u32 sta, u32 tid, u32 eosp, u32 ack)
{
	u32 b, h, w, r3, g, a, ds;

	b = buf_alloc(W(TX_POOL_SMALL));
	if (!b)
		return 0;
	ROM_MEMCLR(b, 136);
	h = b + 116;
	W(b + 4) = h;
	if (MAC(0x380) == 1) {
		H(h + 2) |= 0x200;
		ds = 0;
		HP(2) &= ~0x100u;
	} else {
		H(h + 2) &= ~0x200u;
		ds = 1;
		HP(2) |= 0x100;
		sta_addr_cache();
	}
	HP(2) = (HP(2) & ~12u) + 8;
	HP(2) = (HP(2) & ~0xF0u) + 0xC0;
	HP(24) = 0;
	B(b) = 15;
	if (ds) {
		u32 A = 0x18748, r6, r7;

		r3 = H(A);
		HP(6) = r3;
		r6 = H(A + 2);
		HP(8) = r6;
		r7 = H(A + 4);
		HP(10) = r7;
		HP(12) = H(A + 6);
		HP(14) = H(A + 8);
		HP(16) = H(A + 10);
		HP(18) = r3;
		HP(20) = r6;
		HP(22) = r7;
	} else {
		u32 ST = RADIO_STATE;

		HP(6) = H(sta);
		HP(8) = H(sta + 2);
		HP(10) = H(sta + 4);
		HP(12) = H(ST + 30);
		HP(14) = H(ST + 32);
		HP(16) = H(ST + 34);
		HP(18) = H(ST + 30);
		HP(20) = H(ST + 32);
		HP(22) = H(ST + 34);
	}
	w = (((W(b + 40) & ~3u) + 1) & ~0x40u) & ~0x7F00u;
	W(b + 40) = w;
	a = sta_ht_mode(B(sta + 13));
	W(b + 40) = bf(W(b + 40), a, 4, 2) & ~0x8000u;
	a = sta_flag5(B(sta + 13));
	w = bf(W(b + 40), a, 15, 1) & ~0x800000u;
	W(b + 40) = w;
	a = rt_ht_cls(0, (w >> 4) & 3);
	W(b + 40) = bf(W(b + 40), a, 16, 6);
	a = rt_ant();
	B(b + 43) = a;
	H(b + 32) &= ~15u;
	H(b + 88) = 0;
	W(b + 28) |= 0x3000;
	w = W(b + 40);
	r3 = W(b + 48);
	r3 = bf(r3, w & 3, 0, 2);
	r3 = bf(r3, (w >> 6) & 1, 6, 1);
	r3 = bf(r3, (w >> 8) & 0x7F, 8, 7);
	r3 = bf(r3, (w >> 4) & 3, 4, 2);
	r3 = bf(r3, (w >> 15) & 1, 15, 1);
	r3 = bf(r3, (w >> 23) & 1, 23, 1);
	r3 = bf(r3, (w >> 16) & 0x3F, 16, 6);
	w = (w & 0xFFFFFF) + 0xF000000;
	W(b + 48) = r3;
	W(b + 40) = w;
	B(b + 51) = w >> 24;
	HP(2) &= ~0x4000u;
	r3 = W(b + 48) & ~0x7F00u;
	if (a == 15)
		r3 += 0x1800;
	else if (a == 7)
		r3 += 0x1000;
	else
		r3 += 0x800;
	W(b + 48) = r3;
	W(b + 48) = (r3 & ~0x3F0000u) + 0x10000;
	B(b + 62) = 1;
	B(b + 63) = 1;
	B(b + 38) = 2;
	g = W(0x187B4);
	if (!g)
		W(b + 28) |= 0xC000000;
	if (!ack) {
		u32 q;

		HP(2) |= 0x8000;
		W(b + 28) |= 0x80400000;
		B(b + 39) = 0;
		if (!W(0x187B4))
			B(b + 38) |= 0xC0;
		if (eosp)
			B(b + 39) = 32;
		q = W(b + 4) + 32;
		W(q) = 0;
		B(q + 3) |= 1;
		B(q + 2) = bf(B(q + 2), tid, 6, 2);
		H(q) = eosp ? 12 : 0;
		HP(0) = 4;
	} else {
		W(b + 28) |= 0x80800068;
		if (!g)
			B(b + 38) = 0xC2;
		B(b + 55) |= 1;
		B(b + 54) = bf(B(b + 54), tid, 6, 2);
		if (eosp) {
			H(b + 52) = 12;
			B(b + 39) |= 32;
		} else {
			H(b + 52) = 0;
		}
		HP(0) = 0;
	}
	H(b + 34) = HP(0) + 30;
	H(b + 32) = (H(b + 32) & ~0x60u) + 32;
	W(b + 28) |= 0x20000100;
	if (!tx_submit_key((volatile u8 *)b, H(b + 88), (volatile u8 *)sta)) {
		B(b + 94) = 0;
		H(b + 88) = 10;
		buf_free(b);
	}
	return 0;
}

u32 ndpa_send(u32 sta)
{
	u32 G = DATA_PATH, b, h, w, r6, r2, a, c;

	b = buf_alloc(W(G + 108));
	if (!b)
		return 0;
	ROM_MEMCLR(b, 124);
	h = b + 104;
	W(b + 4) = h;
	if (MAC(0x380) == 1) {
		u32 ST = RADIO_STATE;

		H(h + 6) = H(sta);
		HP(8) = H(sta + 2);
		HP(10) = H(sta + 4);
		HP(12) = H(ST + 30);
		HP(14) = H(ST + 32);
		a = H(ST + 34);
	} else {
		u32 A = 0x18748;

		sta_addr_cache();
		H(h + 6) = H(A);
		HP(8) = H(A + 2);
		HP(10) = H(A + 4);
		HP(12) = H(A + 6);
		HP(14) = H(A + 8);
		a = H(A + 10);
	}
	HP(16) = a;
	a = sta_ht_mode(B(sta + 13));
	W(G + 88) = a;
	if (a == 4)
		W(G + 88) = 2;
	HP(2) = (HP(2) & ~12u) + 4;
	HP(2) = (HP(2) & ~0xF0u) + 0x50;
	B(b) = 1;
	HP(2) &= ~0x4000u;
	HP(2) &= ~0x200u;
	w = ((W(b + 40) & ~0x43u & ~0x7F00u) + 0x500);
	w = bf(w, W(G + 88), 4, 2) & ~0x8000u;
	W(b + 40) = w;
	a = sta_flag5(B(sta + 13));
	w = bf(W(b + 40), a, 15, 1) & ~0x800000u;
	W(b + 40) = w;
	w &= ~0x3F0000u;
	w += W(G + 88) < 2 ? 0x110000 : 0x120000;
	W(b + 40) = w;
	a = rt_ant();
	B(b + 43) = a;
	W(b + 28) |= 0x3002;
	if (a == 15) {
		W(G + 80) = 48;
		r6 = 4;
	} else if (a == 7) {
		W(G + 80) = 32;
		r6 = 3;
	} else {
		W(G + 80) = 16;
		r6 = 2;
	}
	r2 = (((W(b + 48) & ~3u) + 2) & ~0x40u);
	r2 = bf(r2, W(G + 80), 8, 7);
	w = W(b + 40);
	r2 = bf(r2, (w >> 4) & 3, 4, 2);
	r2 = bf(r2, (w >> 15) & 1, 15, 1);
	r2 = bf(r2, (w >> 23) & 1, 23, 1);
	W(b + 48) = r2;
	a = rt_vht_cls(0, (w >> 4) & 3, r6);
	W(b + 48) = bf(W(b + 48), a, 16, 6);
	B(b + 62) = rt_vht_cls(0, (W(b + 40) >> 4) & 3, r6);
	B(b + 63) = rt_vht_cls(0, (W(b + 40) >> 4) & 3, r6);
	H(b + 60) = 0x3F | (H(sta + 10) << 6);
	B(b + 51) = W(b + 40) >> 24;
	W(b + 48) = bf(W(b + 48), W(G + 84), 22, 1);
	B(b + 38) = 2;
	if (!W(0x187B4)) {
		W(b + 28) |= 0xC000000;
		B(b + 38) = 0xC2;
	}
	W(b + 28) |= 0xA0400100;
	B(b + 39) = 0;
	HP(0) = 3;
	H(b + 88) = 0;
	h = W(b + 4);
	H(b + 34) = H(h) + 36;
	c = B(G + 4);
	B(h + 32) = c << 2;
	B(G + 4) = c + 1;
	B(W(b + 4) + 33) = H(sta + 10);
	B(W(b + 4) + 34) = 0;
	if (!tx_submit_key((volatile u8 *)b, H(b + 88), (volatile u8 *)sta)) {
		B(b + 94) = 0;
		H(b + 88) = 10;
		buf_free(b);
	}
	return 0;
}

#define EV(i, b)        rom_q_91e(i, b, 0, 0)

static u64 rem64(u32 lo, u32 hi, u32 d)	/* signed 64-bit remainder (stock 0x180C8) */
{
	register u32 r0 __asm__("r0") = lo, r1 __asm__("r1") = hi;
	register u32 r2 __asm__("r2") = d, r3 __asm__("r3") = 0;

	__asm__ volatile("bl os_ldivmod" : "+r"(r0), "+r"(r1), "+r"(r2), "+r"(r3)
			 : : "ip", "lr", "cc", "memory");
	return ((u64)r3 << 32) | r2;
}

void tx_evt(u32 e)
{
	if (e & 16) {
		W(MAC_COUNTERS + 56) += 1;
		tx_done();
		MAC(0x510) = ~0x8000u;
	}
	if (e & 32) {
		u32 G = DATA_PATH, r6 = 5, k, n, lo, hi, d, i;
		u64 x, y;

		W(G + 52) = MAC(0x890);
		if (MAC(0x890) == 0x200442)
			goto idle;
		while (!(W(G + 8) & 1)) {
			u32 c = r6;

			r6 = (r6 - 1) & 0xFF;
			if (!c || !B(G + 5))
				break;
			rom_6024(1);
		}
		for (k = 0; k < 5000; k++) {
			W(0xC0003108) = 0;
			do
				n = W(0xC0003108) + 1, W(0xC0003108) = n;
			while (n < 4000);
			if (MAC(0x890) == 0x200442)
				goto idle;
		}
		W(RX_COUNTERS + 60) += 1;
		irq_save();
		tx_reclaim_all();
		MAC(0x800) = 2;
		MAC(0x40) = MAC(0x44);
		MAC(0x48) = MAC(0x4C);
		MAC(0x50) = MAC(0x54);
		MAC(0x58) = MAC(0x5C);
		MAC(0x60) = MAC(0x64);
		MAC(0x68) = MAC(0x6C);
		MAC(0x70) = MAC(0x74);
		MAC(0x78) = MAC(0x7C);
		MAC(0x28) = MAC(0x2C);
		MAC(0x14) = MAC(0x10);
		for (i = 0; i < 14; i++)
			W(0x2DE58 + 4 * i) = W(W(TXQ_WRITE + 4 * i));
		if (mac_380_count() > 8) {
			n = 16;
		} else {
			n = mac_380_count();
			if (!n)
				n = 1;
		}
		lo = REG32(CLOCK_US);
		hi = MAC(0x604);
		d = (MAC(0x618) * n) << 10;
		x = ((u64)hi << 32) | lo;
		y = x + d - rem64(lo, hi, d);
		MAC(0x608) = (u32)y;
		MAC(0x60C) = (u32)(y >> 32);
		MAC(0x640) = 2;
		B(EVENT_STATE) = 0xFF;
		hif_c2c_set(0x4000);
		irq_restore();
idle:
		MAC(0x820) = 0x10800;
		MAC(0x510) = ~2u;
		EV(3, 1);
	}
	if (e & 0x8000)
		mac_soft_reset();
	hif_c2c_set(0x400);
}

#define CH(h)   (DMA_CHAINS + 1320 * (h))


void tx_thread(void)
{
	u32 r7 = 0, e, r4;
	volatile u32 aid, q, ent = 0;

	for (;;) {
		e = rtos_q_recv(3, 0xFFFF, 1);
		if (!W(0x18B10))
			continue;
		/* feature baq1: the queues that were closed, every 40 ms (airtime_tick) and no longer
		 * once a second: the host can open a session there 40 to 80 ms after it closed one,
		 * not 1 to 2 s */
		if (e & 4) {
			txq_stop_tick();
			e &= ~4u;
			if (!e)
				continue;
		}
		if (e & 64) {
			ps_buf_age();
			e &= ~64u;
			if (!e)
				continue;
			if (e & 1)
				REG32(0x80000C20) |= 1;
			W(DATA_PATH + 56) += 1;
			if (!pool_free_cnt(W(TX_POOL_LARGE)) && !pool_free_cnt(W(TX_POOL_SMALL)))
				W(DATA_PATH + 60) += 1;
			EV(3, e);
			continue;
		}
		if (txq_kick(e))
			tx_done();
		tx_ps_dispatch(e);
		tx_evt(e);
		B(DATA_PATH + 5) = 1;
		W(TX_QUEUE_PICKED) = tx_pick_q();
		for (;;) {
			u32 r6;

			if (r7 == 1) {
				tx_done();
				W(DMA_CHAIN_HALF) ^= 1;
				r7 = 0;
			} else {
				tx_done();
				r4 = rx_chain_build();
				if (!r4) {
					u32 v = tx_pick_q();

					W(TX_QUEUE_PICKED) = v;
					if (v)
						continue;
					B(DATA_PATH + 5) = 0;
					hif_c2c_set(1);
					REG32(0x80000C20) |= 1;
					if (MAC(0x10) == MAC(0x14))
						MAC(0x510) = ~0x8000u;
					else
						EV(3, 16);
					break;
				}
				hdma_start(0, CH(W(DMA_CHAIN_HALF)) + 40);
				if (r4 > 255)
					tx_done();
				dma_wait_ack(0);
			}
			r6 = CH(W(DMA_CHAIN_HALF));
			ent = 0;
			for (r4 = 0; W(r6 + 4) > r4; r4 = (r4 + 1) & 0xFFFF) {
				u32 r5 = r6 + 64 * r4 + 296, b, len;

				ent = 0;
				b = W(r6 + 16 * r4 + 48);
				if (B(r5 + 1) & 0x80) {
					buf_free(b - 116);
					W(RX_COUNTERS + 32) += 1;
					W(r5 + 60) |= 1;
					B(r5 + 1) &= 0x7F;
					rx_stat_pop((volatile u8 *)r5);
					continue;
				}
				r5 = tx_from_host((volatile u8 *)r5, b, &aid, &q, &ent);
				W(RX_COUNTERS + 84) += 1;
				if (!r5)
					continue;
				len = H(W(r5 + 4));
				/* feature null1: a null / QoS null frame of the host has no body and the
				 * stock drops it with the empty frames.  The hardware sends nothing for a
				 * zero length (feature bcn2): give it four zero bytes, the length of the
				 * firmware's own null frames (null_send) */
				if (!len && (H(W(r5 + 4) + 2) & 0x7C) == 0x48) {
					len = 4;
					H(W(r5 + 4)) = 4;
					W(W(r5 + 4) + 32) = 0;
				}
				if (len > 4000 || !len) {
					W(DATA_PATH + 76) += 1;
					W(RX_COUNTERS + 36) += 1;
					buf_free(r5);
					continue;
				}
				if (W(r6 + 4) == 1 || r4 == 1) {
					W(DMA_CHAIN_HALF) ^= 1;
					if (rx_chain_build()) {
						hdma_start(0, CH(W(DMA_CHAIN_HALF)) + 40);
						r7 = 1;
					} else {
						W(DMA_CHAIN_HALF) ^= 1;
						r7 = 0;
					}
				}
				if (H(W(r5 + 4) + 2) & 0x4000)
					tx_encrypt((volatile u8 *)r5, (volatile u8 *)ent);
				W(MAC_COUNTERS + 72) += 1;
				tx_prepare((volatile u8 *)r5, (volatile u8 *)ent, q, aid);
			}
			if (r7 == 1) {
				dma_wait_ack(0);
				W(DMA_CHAIN_HALF) ^= 1;
			}
			dma_chain_kick();
		}
	}
}
