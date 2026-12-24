/* macisr.c - MAC interrupt service, open-source.
 *   mac_isr()   stock 0x6E2E  read the MAC interrupt causes (0xA510 main,
 *       0xA540 secondary), acknowledge them and dispatch: radar (DFS), TX
 *       queue hang check, counters, RTOS events (rom_q_91e), the TBTT path
 *       (DTIM tick, per-TID power-save map, buffered-traffic announce, TSF
 *       timer re-arm via a signed 64-bit modulo), CSA countdown per beacon,
 *       PHY error snapshots, MAC soft reset on FIFO errors; finally re-enable
 *       the interrupt (0x90008008 bit 10).  Transcribed branch for branch.
 */
#include "os.h"

#define EV(i, b)        rom_q_91e(i, b, 0, 0)

static u64 rem64(u32 lo, u32 hi, u32 d)	/* signed 64-bit remainder (stock 0x180C8) */
{
	register u32 r0 __asm__("r0") = lo, r1 __asm__("r1") = hi;
	register u32 r2 __asm__("r2") = d, r3 __asm__("r3") = 0;

	__asm__ volatile("bl os_ldivmod" : "+r"(r0), "+r"(r1), "+r"(r2), "+r"(r3)
			 : : "ip", "lr", "cc", "memory");
	return ((u64)r3 << 32) | r2;
}

void mac_isr(void)
{
	u32 a = MAC(0x510), b = MAC(0x540), r7;

	(void)MAC(0x9E0);
	if (b & 24) {
		if (dfs_tick())
			hif_c2c_set(0x80);
		MAC(0x540) = ~24u;
	}
	if (b & (1u << 29)) {
		if (!MAC(0xA94)) {
			B(EVENT_STATE) = 4;
			hif_c2c_set(0x4000);
		}
		if (!MAC(0xB94)) {
			B(EVENT_STATE) = 5;
			hif_c2c_set(0x4000);
		}
		if (!REG32(0x8000BC9C)) {
			B(EVENT_STATE) = 6;
			hif_c2c_set(0x4000);
		}
		if (!REG32(0x8000BD9C)) {
			B(EVENT_STATE) = 7;
			hif_c2c_set(0x4000);
		}
		MAC(0x540) = ~(1u << 29);
	}
	if (b & (1u << 31)) {
		W(EVENT_STATE + 8) += 1;
		EV(3, 0x8000);
		MAC(0x540) = ~(1u << 31);
	}
	if (b & (1u << 9)) {
		W(EVENT_STATE + 12) += 1;
		MAC(0x540) = ~(1u << 9);
	}
	if (b & (1u << 22)) {
		W(EVENT_STATE + 16) += 1;
		W(EVENT_STATE + 20) = MAC(0xC50);
		W(EVENT_STATE + 24) = MAC(0xC54);
		MAC(0x540) = ~(1u << 22);
	}
	if (a & (1u << 26)) {
		MAC(0x510) = ~(1u << 26);
		EV(2, 2);
	}
	if (a & (1u << 31))
		EV(2, 0x80);
	if (a & (1u << 11))
		EV(2, 4);
	if (a & (1u << 12)) {
		EV(2, 0x40);
		MAC(0x510) = ~(1u << 12);
	}
	if (a & (1u << 7))
		EV(2, 1);
	if (W(SOFTAP_MODE)) {
		if (!(a & (1u << 28)))
			goto tbtt_done;
		if (!((MAC(0x970) >> 24) & 7)) {
			if (mac_380_count() > 8) {
				u32 p, r1, r2, base, k, ht;

				if (MAC(0x2EC) & 1) {
					B(RADIO_STATE + 440) = 8;
					dtim_tick(8, 1);
					p = 0xC0003104;
				} else {
					B(RADIO_STATE + 440) = 0;
					dtim_tick(0, 1);
					p = 0xC000308C;
				}
				MAC(4) = W(p);
				r1 = MAC(0x2F4);
				r2 = 0;
				base = B(RADIO_STATE + 440);
				ht = *(volatile u16 *)BCN_INTERVAL_MIN;
				for (k = base; k < base + 8; k++) {
					u32 bit = 1u << (k - base);

					if (B(RADIO_STATE + k + 404) & 1) {
						r1 |= bit;
						if (ht)
							r2 |= (B(RADIO_STATE + k + 420) & 0xF) << ((k - base) * 4);
					} else {
						r1 &= ~bit;
					}
				}
				MAC(0x2F0) = r2;
				MAC(0x2F4) = r1;
				r7 = 16;
				goto ann;
			}
			B(RADIO_STATE + 440) = 0;
			dtim_tick(0, 0);
		}
		r7 = mac_380_count();
ann:
		{
			u32 x = MAC(0x2E8), y = B(RADIO_STATE + 440);

			if (B(RADIO_STATE + y + x + 443) == 1 || B(RADIO_STATE + y + x + 388) == 1) {
				ac_mark(x + y);
				EV(3, 1);
			}
		}
		if (W(0x191EC) && r7 && !MAC(0x2E8)) {
			u32 n = MAC(0x2E0) + 1, lo = REG32(CLOCK_US), hi = MAC(0x604), d;
			u64 x, y;

			d = (MAC(0x618) * n) << 10;
			x = ((u64)hi << 32) | lo;
			y = x + d - rem64(lo, hi, d);
			MAC(0x608) = (u32)y;
			MAC(0x60C) = (u32)(y >> 32);
			MAC(0x640) = 2;
			W(0x191EC) = 0;
		}
		MAC(0x510) = ~(1u << 28);
tbtt_done:
		if (a & (1u << 27)) {
			r7 = 0;
			if (W(RADIO_STATE + 44))
				r7 = (MAC(0x970) >> 24) & 7;
			csa_tick(r7);
			if (mac_380_count() > 8)
				csa_tick(r7 + 8);
			MAC(0x510) = ~(1u << 27);
		}
	}
	if (a & (1u << 15))
		EV(3, 16);
	if (!W(SOFTAP_MODE) && (a & (1u << 27)))
		MAC(0x510) = ~(1u << 27);
	if (a & 1)
		MAC(0x510) = ~1u;
	if (a & 2) {
		u32 c = W(EVENT_STATE + 4) + 1;

		W(EVENT_STATE + 4) = c;
		if (MAC(0x890) != 0x200442) {
			u32 k;

			W(0x18B6C) = 1;
			W(MAC_COUNTERS + 32) += 1;
			W(EVENT_STATE + 4) = c + 1;
			W(EVENT_STATE + 28) |= 8;
			k = B(EVENT_STATE + 1);
			W(0x1E9A0 + 4 * k) = MAC(0x890);
			W(0x1E9B4 + 4 * k) = MAC(0x8D8);
			W(0x1E9C8 + 4 * k) = MAC(0x8DC);
			W(0x1E9DC + 4 * k) = MAC(0x8E0);
			k = (k + 1) & 0xFF;
			B(EVENT_STATE + 1) = k;
			if (k > 4)
				B(EVENT_STATE + 1) = 0;
			W(RX_COUNTERS + 56) += 1;
			EV(3, 32);
		} else {
			MAC(0x820) = 0x10800;
		}
	}
	if (a & 4) {
		W(EVENT_STATE + 28) |= 16;
		W(MAC_COUNTERS + 40) += 1;
		MAC(0x510) = ~4u;
	}
	if (a & 8) {
		W(EVENT_STATE + 28) |= 32;
		EV(2, 16);
	}
	if (a & 16) {
		W(EVENT_STATE + 28) |= 64;
		mac_soft_reset();
		MAC(0x510) = ~16u;
	}
	if (a & 32) {
		W(EVENT_STATE + 28) |= 128;
		mac_soft_reset();
		MAC(0x510) = ~32u;
	}
	if (a & 64)
		EV(2, 0x400);
	if (a & (1u << 13))
		EV(2, 0x100);
	if (W(EVENT_STATE + 28))
		EV(0, 0x8000);
	REG32(0x90008008) |= 0x400;
}
