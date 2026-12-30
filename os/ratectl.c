/* ratectl.c - per-station TX rate adaptation and airtime statistics, open-source.
 *   airtime_tick()        stock 0xB318  10 ms tick (timer callback): ADDBA /
 *       antenna timers, per-station airtime counters and rate adaptation,
 *       RX rate histograms, 1 s airtime window
 *   sta_air_accum(k)      stock 0x1482E per-AC TX / retry counters of station k
 *   air_window()          stock 0x74B6  100-tick airtime window per AC
 *   minmaxavg(v, st, n)   stock 0x746E  min / max / running average
 *   rate_adapt(s)         stock 0xAD46  rate adaptation step of station s
 *   rate_probe_eval(s)    stock 0xAC6E  decide after a probe rate
 *   rate_better(a, b, s)  stock 0xAB88  history entry with the higher goodput
 *   rate_per(s, out)      stock 0xAAA0  packet error rate class (0 good, 1, 2 bad)
 *   rate_hist_push(s, p)  stock 0xAB2C  record (rate index, PER)
 *   rate_up_idx(i, s)     stock 0xB29E  next rate index, capped
 */
#include "os.h"

#define S(o)    W((u32)s + (o))
#define SB(o)   B((u32)s + (o))
#define FL      0xC0003112u

u32 rate_up_idx(u32 i, volatile u8 *s)
{
	u32 m = S(88);

	return m > i ? i + 1 : m;
}

u32 rate_hist_push(volatile u8 *s, const volatile u32 *pv)
{
	u32 n = S(92), k = S(96), e;

	S(92) = n + 1;
	e = (u32)s + 12 * k;
	W(e + 52) = S(48);
	W(e + 56) = *pv;
	return 1;
}

u32 rate_per(volatile u8 *s, volatile u32 *out)
{
	u32 tx, rt, q;

	irq_save();
	tx = S(8);
	rt = S(12);
	if (SB(578)) {
		u32 x = S(24);

		if (x > tx) {
			irq_restore();
			return 2;
		}
		tx -= x;
	}
	if (!tx) {
		irq_restore();
		return 2;
	}
	q = ROM_UDIV(rt * 100, tx);
	*out = q;
	*out = q < 100 ? 100 - q : 0;
	irq_restore();
	if (tx >= W(AIRTIME + 24))
		return *out < W(AIRTIME + 16) ? 1 : 0;
	if (tx >= W(AIRTIME + 28))
		return *out < W(AIRTIME + 20) ? 2 : 0;
	if (tx >= W(AIRTIME + 32))
		return *out < 100 ? 2 : 0;
	if (S(32) < 1000)
		return 2;
	return *out < 100 ? 1 : 0;
}

static u32 goodput(volatile u8 *s, u32 a)
{
	u32 e = (u32)s + 12 * a, w = S(8 * W(e + 52) + 104), v;

	if ((w & 3) == 1) {
		v = W(0x18EE0 + 8 * ((w >> 8) & 0x7F) + 4 * ((w >> 4) & 3));
	} else if ((w & 3) == 2) {
		v = rt_rate_kbps((w >> 8) & 0xF, (((w >> 8) & 0x7F) >> 4) & 3, (w >> 4) & 3, (w >> 6) & 1);
		if (v > 0xAB630)
			v = 0xAB630;
	} else {
		v = W(0x18EA8 + 4 * ((w >> 8) & 0x7F));
	}
	return (100 - W(e + 56)) * v;
}

u32 rate_better(u32 a, u32 b, volatile u8 *s)
{
	u32 ga = goodput(s, a);

	return ga < goodput(s, b) ? b : a;
}

u32 rate_probe_eval(volatile u8 *s)
{
	u32 top = SB(572), c, n;
	volatile u32 pv;

	if (rate_per(s, &pv) == 2)
		return 0;
	rate_slot_clr((volatile u32 *)s);
	rate_hist_push(s, &pv);
	c = rate_better(S(96) & 0xFF, 0, s);
	if (c == 0) {
		if (S(92) < 3) {
			u32 m = S(96);

			if (m != 1) {
				if (m != 2)
					return 0;
				goto keep;
			}
			if (B(FL) != 1 || S(44) + 1 != top)
				goto up;
		}
keep:
		S(96) = 0;
		rate_apply(s, S(44));
		S(40) = 1000;
		return 1;
up:
		S(96) = 2;
		n = rate_up_idx(S(44), s);
		rate_apply(s, n);
		return 0;
	}
	if (c == 1) {
		S(40) = 100;
		if (S(44) == top && B(FL) == 1)
			S(40) = 1000;
		S(96) = 0;
		n = S(48);
	} else if (c == 2) {
		S(40) = 10;
		n = S(48);
		if (n + 1 == top && B(FL) == 1)
			S(40) = 1000;
		S(96) = 0;
	} else {
		return 0;
	}
	S(44) = n;
	rate_apply(s, n);
	return 1;
}

u32 rate_adapt(volatile u8 *s)
{
	u32 st = S(96), h, r, n;
	volatile u32 pv;

	if (W(AIRTIME + 4))
		return st & 0xFF;
	S(32) += 10;
	S(36) += 10;
	h = (H(FL + 2) + 10) & 0xFFFF;
	H(FL + 2) = h;
	if (h >= 1000)
		B(FL) = 0;
	/* A faster rate is tried and nobody answers: rate_probe_eval() waits for more frames, which
	 * hardly go any more (0.2 s without an answer, seen on the air).  Back to the rate that works,
	 * and the next try in a second, as after any other that failed: the silence may come from a
	 * collision, and with more the client stayed at a slow rate for tens of seconds. */
	if (st == 2 && S(48) > S(44) && softba_silent(S(0))) {
		S(96) = 0;
		rate_apply(s, S(44));
		S(40) = 1000;
		ac_blk_clr((u32)s);
		goto out;
	}
	if (st) {
		if (rate_probe_eval(s) == 1)
			ac_blk_clr((u32)s);
		goto out;
	}
	r = rate_per(s, &pv);
	if (r == 2)
		goto out;
	rate_slot_clr((volatile u32 *)s);
	if (!r) {
		rate_hist_push(s, &pv);
		n = S(44);
		if (n) {
			S(96) = 1;
			if (!SB(578) || SB(579) <= n)
				n--;
			rate_apply(s, n);
			goto out;
		}
		S(96) = 2;
		n = rate_up_idx(n, s);
		rate_apply(s, n);
		goto out;
	}
	if (S(44) == S(88) || S(36) < S(40) || !S(28))
		goto out;
	rate_hist_push(s, &pv);
	S(96) = 2;
	n = rate_up_idx(S(44), s);
	rate_apply(s, n);
out:
	return S(96) ? 1 : 0;
}

void sta_air_accum(u32 k)
{
	volatile u8 *s = (volatile u8 *)(STA_RATES + 596 * k);
	u32 t, r7 = 0;

	if (!SB(578))
		return;
	for (t = 0; t < 4; t++) {
		u32 a0, a1, a5;

		if (!(SB(578) & (1u << t)))
			continue;
		irq_save();
		if (t < 2)
			r7 = t << 8;
		else if (t == 2)
			r7 = 0x1200;
		else
			r7 = 0x1300;
		if (B(0x1C47C) == 1) {
			a0 = a1 = a5 = 0;
		} else {
			u32 a = MAC_REGS + r7 + 0xA54;

			a5 = W(a + 20);
			a0 = W(a);
			a1 = W(a + 4);
			if (a0)
				S(100) = 0;
		}
		if (a5 > W(0x19004))
			a5 = W(0x19004);
		S(4) += a0;
		S(24) = a5;
		S(28) = S(28) + a0;
		W(0xC0006348 + 4 * t) = a0 - a1;
		S(12) += a1;
		S(8) += a0;
		irq_restore();
	}
}

u32 minmaxavg(u32 v, volatile u32 *st, volatile u8 *n)
{
	if (!st[1]) {
		st[0] = v;
		st[1] = v;
		st[2] = v >> 3;
		*n = 1;
		return 1;
	}
	if (st[1] < v)
		st[1] = v;
	else if (st[0] > v)
		st[0] = v;
	if (*n < 8) {
		st[2] = st[2] + (v >> 3);
		*n = *n + 1;
		return *n;
	}
	st[2] = (3 * v + 5 * st[2]) >> 3;
	return st[2];
}

void air_window(void)
{
	u32 C = MAC_CTX, I = 0x18D00, P = 0x20068, Q = 0x20048, i, a, b;

	W(C + 460) += 1;
	a = B(I);
	b = B(I + 1);
	if (!(a | b)) {
		for (i = 0; i < 8; i++)
			W(P + 4 * i) = W(C + 32 + 4 * i);
		B(I + 1) = 1;
	} else {
		for (i = 0; i < 8; i++) {
			u32 cur = W(C + 32 + 4 * i), prev = W(P + 4 * i);

			W(Q + 4 * i) = cur - prev + W(Q + 4 * i);
			W(P + 4 * i) = cur;
		}
		a = (a + 1) & 0xFF;
		B(I) = a;
		if (a == 100) {
			for (i = 0; i < 8; i++) {
				if (W(Q + 4 * i))
					minmaxavg(W(Q + 4 * i), (volatile u32 *)(C + 12 * i + 160),
						  (volatile u8 *)(0x1F710 + i + 48));
				W(Q + 4 * i) = 0;
				W(P + 4 * i) = W(C + 32 + 4 * i);
			}
			B(I) = 0;
		}
	}
	B(I + 2) = (B(I + 2) + 1) & 7;
	W(I + 8) += 1;
}

void airtime_tick(void)
{
	u32 A = 0x1C468, Sx = 0x1C474, C = MAC_CTX, p;

	if ((W(0x18B48) | W(0x18B4C)) && !(B(0x18D02) & 3))
		rom_q_91e(3, 4, 0, 0);
	if (B(A + 5) && B(A + 2)) {
		u32 go = 1;

		if (!B(A)) {
			u32 c = B(A + 8);

			B(A + 8) = c + 1;
			go = c == B(A + 7);
		}
		if (go) {
			rom_q_91e(3, 2, 0, 0);
			B(A + 8) = 0;
			if (B(A))
				B(A + 2) = 0;
		}
	}
	if (B(Sx) == 3) {
		u32 c = W(Sx + 4);

		W(Sx + 4) = c + 1;
		if (c >= W(Sx + 12) && B(Sx + 8) != 2) {
			rom_q_91e(3, 8, 0, 0);
			W(Sx + 4) = 0;
		}
	}
	if (!W(FIXED_RATE_ON)) {
		mq_reset();
		while (mq_pop(&p) == 1) {
			u32 k;

			if (!H(p + 10))
				continue;
			k = B(p + 13);
			sta_air_accum(k);
			if (B(p + 7) != 2)
				rate_adapt((volatile u8 *)(STA_RATES + 4 * (u32)((s32)(s16)k * 149)));
		}
	} else {
		W(C + 268) += MAC(0xA54);
		W(C + 272) += MAC(0xA58);
		W(C + 296) += MAC(0xB54);
		W(C + 300) += MAC(0xB58);
	}
	mq_reset();
	while (mq_pop(&p) == 1) {
		u32 k, n, a, b, c, d;

		if (!H(p + 10))
			continue;
		k = B(p + 13);
		n = B(0x18D03);
		if (!n && B(0x20088 + k) == 0xFF) {
			B(0x20088 + k) = n;
			os_memcpy((void *)(C + 1288 * n + 464), (const void *)p, 6);
			n = B(0x18D03);
			os_memcpy((void *)(C + 28 * n + 312), (const void *)p, 6);
			n = B(0x18D03);
			H(C + 1288 * n + 470) = 1;
			H(C + 28 * n + 318) = 1;
			B(0x18D03) = n + 1;
		}
		if (B(0x20088 + k))
			continue;
		a = B(0x18D3A);
		d = B(0x18D3D);
		b = B(0x18D3B);
		c = B(0x18D3C);
		if (a == 1) {
			u32 x;

			if (d >= 24)
				continue;
			x = B(0x18D1A + d);
			if (x == 0xFF)
				continue;
			W(C + 136 * (c & 1) + 68 * b + 4 * x + 520) += 1;
		} else if (a == 2) {
			u32 e = d & 15;

			if (e >= 10)
				continue;
			W(C + 240 * ((d >> 4) & 3) + 80 * (c & 3) + 40 * b + 4 * e + 792) += 1;
		} else {
			u32 x;

			if (d >= 14)
				continue;
			x = B(0x18D0C + d);
			if (x == 0xFF)
				continue;
			W(C + 4 * x + 472) += 1;
		}
	}
	air_window();
}
