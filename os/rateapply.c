/* rateapply.c - per-station rate table apply, open-source.
 *   rate_apply(s, n)    stock 0xA152  build station s's TX rate table (SQRAM
 *       0xC00B57AC + 160 * id) from its rate list (s + 104, 8 bytes each)
 *       starting at index n: three retry series, the fallback, the
 *       management / BA entries, the retry-count fields (total 0x18B84), the
 *       A-MPDU limit hysteresis (s + 588), the EDCA profile, and re-stamp the
 *       rate word of the frames already queued for its BSS queues.
 *   rate_sta_set(s, n)  stock 0xB27E  current index n, apply, reset
 *   rate_sta_reset(s)   stock 0xA444  rate_sta_set at s + 88, clear s + 100
 */
#include "os.h"

#define S(o)    (*(volatile u32 *)((u32)s + (o)))
#define SB(o)   (*(volatile u8 *)((u32)s + (o)))
#define T(o)    (*(volatile u32 *)(t + (o)))

static u32 rc(u32 x, u32 add)	/* retry count field (bits 16..19) = add, bit 31 clear */
{
	return ((x & ~0xF0000u) + add) & ~0x80000000u;
}

static u32 fld(u32 x)
{
	return (x >> 16) & 0xF;
}

u32 rate_apply(volatile u8 *s, u32 n)
{
	u32 t = RATE_WORDS + 48 + 160 * S(0), i, g, w;

	S(48) = n;
	for (i = 0; i < 3; i++) {
		u32 d = n - i, e = t + 8 * i;

		if (d < 58) {
			T(8 * i) = S(104 + 8 * d);
			T(8 * i + 4) = S(108 + 8 * d);
		} else {
			T(8 * i) = S(104);
			T(8 * i + 4) = S(108);
		}
		w = T(8 * i);
		if (w & 3) {
			*(volatile u32 *)(e + 32) = w;
			*(volatile u32 *)(e + 36) = *(volatile u32 *)(e + 4);
		} else if (sta_w34(S(0)) & 1) {
			rate_word((volatile u32 *)(e + 32), 1, 0, 0, S(0) & 0xFF);
		} else {
			*(volatile u32 *)(e + 32) = S(104 + 8 * S(580));
			*(volatile u32 *)(e + 36) = S(108 + 8 * S(580));
		}
		*(volatile u32 *)(e + 32) |= 0x800000;
		*(volatile u32 *)(e + 4) = rc(*(volatile u32 *)(e + 4), 0x20000);
		T(8 * i) |= 0x800000;
		*(volatile u32 *)(e + 36) = rc(*(volatile u32 *)(e + 36), 0x20000);
	}
	w = S(104);
	T(24) = w;
	w |= 0x800000;
	T(24) = w;
	T(28) = S(108);
	if (!(w & 3)) {
		rate_word((volatile u32 *)(t + 56), 1, 0, 0, S(0) & 0xFF);
	} else {
		T(56) = S(104);
		T(60) = S(108);
	}
	T(56) |= 0x800000;
	for (i = 4; i < 8; i++) {
		T(8 * i + 32) = T(56);
		T(8 * i + 36) = (T(60) & ~0xF0000u) + 0x10000;
	}
	g = REG32(RETRY_LIMIT);
	w = fld(T(4)) + fld(T(12)) + fld(T(20));
	T(28) = (T(28) & ~0xF0000u) | (((g - w + 1) & 0xF) << 16);
	w = fld(T(36)) + fld(T(44)) + fld(T(52));
	T(60) = (T(60) & ~0xF0000u) | (((g - w + 1) & 0xF) << 16);
	if (SB(579) <= n) {
		sta_ampdu_lim(s);
		S(588) = 0;
	} else {
		u32 c = S(588) + 1, lim;

		S(588) = c;
		lim = REG32(CUR_BAND) == 1 ? REG32(AIRTIME + 12) : REG32(AIRTIME + 8);
		if (c < lim) {
			sta_ampdu_lim(s);
		} else {
			sta_ampdu_lim(s);
			S(588) = 0;
			if (SB(578))
				for (i = 0; i < 4; i++)
					if (SB(578) & (1u << i))
						bss_evt_set(tid_queue(i));
		}
	}
	for (i = 0; i < 8; i++) {
		s32 d = (s32)(n - i);

		if (d >= 0) {
			u32 a = S(104 + 8 * d);

			T(8 * i + 96) = a;
			T(8 * i + 100) = (S(108 + 8 * d) & ~0xF0000u) + 0x10000;
			T(8 * i + 96) = a | 0x800000;
		}
	}
	T(156) = (T(156) & ~0xF0000u) | (((REG32(RETRY_LIMIT) - 8) & 0xF) << 16);
	edca_adapt((const volatile u32 *)((u32)s + 104 + 8 * n), s);
	MAC(0x194) |= 1;
	if (SB(578) && (SB(578) >> 2)) {
		irq_save();
		for (i = 0; i < 4; i++) {
			u32 x, r, end;

			if (!(SB(578) & (1u << i)))
				continue;
			x = tid_queue(i);
			r = REG32(REG32(TXQ_READ + 4 * x));
			end = REG32(REG32(TXQ_WRITE + 4 * x)) & 0x1FF;
			while ((r & 0x1FF) != end) {
				u32 v = REG32((x << 9) | ((r & 0xFF) << 1) | REG32(MAC_REGS));

				if (v + 0x40000000 <= 0xC0000)
					REG32(v + 40) = T(32);
				r = (r + 2) & 0x1FF;
			}
		}
		irq_restore();
	}
	rate_slot_clr((volatile u32 *)s);
	S(28) = 0;
	S(36) = 0;
	return n;
}

u32 rate_sta_set(volatile u8 *s, u32 n)
{
	S(48) = n;
	S(44) = n;
	rate_apply(s, n);
	S(96) = 0;
	rate_slot_clr((volatile u32 *)s);
	ac_blk_clr((u32)s);
	return 1;
}

u32 rate_sta_reset(volatile u8 *s)
{
	rate_sta_set(s, S(88) & 0xFF);
	S(100) = 0;
	return 1;
}
