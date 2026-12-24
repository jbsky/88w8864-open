/* rate_word.c - small runtime leaves, open-source.
 *   peer_q_unlink(k, node, q)   stock 0x7F7A   drop node from peer k's queue q
 *                                              (entry 0xC00AB7F8 + 92 k; counters
 *                                              first, under irq_save)
 *   rt_cap_ok(sel, rate)        stock 0x1302C  rate allowed for the current mode
 *                                              (0x19208) - antenna 7 only
 *   rt_mgmt_word(st, idx)       stock 0xF2D4   management rate word (SQRAM
 *                                              0xC0003144) to MAC 0xA138/0xA13C
 */
#include "os.h"

u32 peer_q_unlink(u32 k, u32 node, u32 q)
{
	u32 e = PEER_QUEUES + 92 * k, h = e + 4 * q, p, n;

	p = REG32(h + 24);
	irq_save();
	if (REG8(e + 0x4C + q))
		REG32(e + 0x48) -= 1;
	else
		REG32(e + 0x10) -= 1;
	REG32(e + 0x44) -= 1;
	irq_restore();
	for (; p; p = REG32(p + 4)) {
		if (p != node)
			continue;
		n = REG32(p + 8);
		if (n)
			REG32(n + 4) = REG32(p + 4);
		else
			REG32(h + 24) = REG32(p + 4);
		n = REG32(p + 4);
		if (n)
			REG32(n + 8) = REG32(p + 8);
		else
			REG32(h + 44) = REG32(p + 8);
		break;
	}
	return 0;
}

u32 rt_cap_ok(u32 sel, u32 rate)
{
	u32 a = rt_ant(), m;

	if (a != 7)
		return a;
	m = REG32(0x19208);
	if (!sel) {
		if ((m == 1 || m == 3 || m == 5) && rate >= 5)
			return REG32(0x1920C);
		return a;
	}
	if (m == 2 || m == 3) {
		if (rate - 13 <= 2 || rate - 5 <= 2)
			return REG32(0x1920C);
		return a;
	}
	if ((m == 4 || m == 5) && rate <= 15)
		return REG32(0x1920C);
	return a;
}

#define MGMT    (*(volatile u32 *)0xC0003144)

u32 rt_mgmt_word(void *st, u32 idx)
{
	u32 v = MGMT, n = idx;

	if (ST32(st, ST_BAND) == 1)
		n = idx > 5 ? idx : 5;
	MGMT = (v & ~0xF00u) | ((n & 0xF) << 8);
	v = (MGMT & ~0xF000u) | ((rt_leg_cls(idx) & 0xF) << 12);
	MGMT = v;
	MAC(0x138) = v;
	MAC(0x13C) = rt_word(st, idx);
	return 1;
}
