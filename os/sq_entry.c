/* sq_entry.c - 160-byte entries of the queues in SQRAM, open-source.
 *   sq_ent(i)           stock 0xB588   \
 *   sq_ent_20(i)        stock 0xB5A0    > SQRAM 160-byte entry of slot i (+0 / +32 / +96)
 *   sq_ent_60(i)        stock 0xB5BA   /
 */
#include "os.h"

static u32 sq_base(u32 i)
{
	s32 k = (s32)(s16)i * 149;

	return 0xC00B57AC + 160 * REG32(STA_RATES + 4 * k);
}

u32 sq_ent(u32 i)
{
	return sq_base(i);
}

u32 sq_ent_20(u32 i)
{
	return sq_base(i) + 32;
}

u32 sq_ent_60(u32 i)
{
	return sq_base(i) + 96;
}
