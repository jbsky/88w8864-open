/* dfs_classify.c - small runtime leaves, open-source.
 *   dfs_classify(pri, w, cnt, st)      stock 0x16B8C  match a pulse against
 *                                      the domain's PRI tables; type | match
 *   mq_timer_set(q, v, period)         stock 0x10376  MAC timer q (0..3)
 *   rt_word(st, idx)                   stock 0xF278   rate word for st's band
 *                                      and width
 */
#include "os.h"

static u32 pri(u32 p, u32 w, u32 n, u32 off, volatile u8 *cnt, u32 type)
{
	u32 r = dfs_pri_match(p, w, n, (const volatile u16 *)(DFS_STATE + off), cnt);

	return r == 0xFFFF ? r : r | type;
}

u32 dfs_classify(u32 p, u32 w, volatile u8 *cnt, void *st)
{
	u32 dom = REG32(DFS_STATE + 0x1C), ch;

	if (dom == 1)
		return pri(p, w, 6, 0x50, cnt, 0x100);
	if (dom == 2)
		return pri(p, w, 5, 0x8C, cnt, 0x200);
	if (dom != 3)
		return 0xFFFF;
	ch = ST32(st, ST_CH);
	if (ch - 0x34 <= 0xC)
		return pri(p, w, 2, 0xBE, cnt, 0x300);
	if (ch - 0x64 <= 0x28)
		return pri(p, w, 7, 0xD2, cnt, 0x310);
	return 0xFFFF;
}

#define TA      0x8000A424u
#define TB      0x8000A320u

void mq_timer_set(u32 q, u32 v, u32 period)
{
	u32 a, b, c, d, bit;

	switch (q) {
	case 0: a = TA - 0x30; c = TB + 0x70; d = TA + 0x5C; bit = 2; break;
	case 1: a = TA - 0x10; c = TB + 0x80; d = TA + 0x6C; bit = 0x20; break;
	case 2: a = TA - 8; c = TA - 0x80; d = TA + 0x70; bit = 1; break;
	case 3: a = TA; c = TA - 0x7C; d = TA + 0x74; bit = 0x40; break;
	default: return;	/* stock: uninitialised registers, callers pass 0..3 */
	}
	b = a - 4;
	REG32(a) = v;
	REG32(b) = period;
	REG32(c) = 0x1000;
	REG32(TB) |= bit;
	REG32(d) = TB << 26;
}

u32 rt_word(void *st, u32 idx)
{
	u32 w = 0, bw, r4, x;

	if (ST32(st, ST_BAND) == 1)
		w = (idx > 5 ? idx : 5) << 8 & 0x7F00;
	else
		w = (idx & 0x7F) << 8;
	bw = ST32(st, ST_WIDTH);
	if (bw >= 4)
		w = (w & ~0x30u) + 0x20;
	else
		w = (w & ~0x30u) | ((bw & 3) << 4);
	r4 = w & ~0x40u;
	r4 = (r4 & 0x00FFFFFF) | (rt_ant() << 24);
	r4 &= ~0x8000u;
	x = rt_leg_cls((r4 >> 8) & 0x7F);
	r4 = (r4 & ~0x3F0000u) | ((x & 0x3F) << 16);
	x = rt_leg_cls((r4 >> 8) & 0x7F);
	return r4 | (x << 28);
}
