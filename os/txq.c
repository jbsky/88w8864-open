/* txq.c - 88W8864 per-queue configuration (stock 0x9A88), open-source.
 *
 *   txq_cfg(q, t, a, b, c)  t = 5-byte descriptor ([2..4]), a = mode
 *   (4 / 5 query the rate code through stock 0x99A4), b and c stored with
 *   it in the queue block at 0xC00ACFA4.  Returns 0xC00ACFA4 as stock.
 *   tid_queue(i)       stock 0x16438 byte 0x1982C + i
 *   ac_mark(i)             stock 0x31CA   flag byte 0x18C2A + i
 */
#include "os.h"

#define G	0xC00030D0u
#define QB	0xC00ACF64u

typedef u32 (*fn3r)(u32, u32, u32);
typedef void (*fn2v)(u32, u32);

u32 txq_cfg(u32 q, u8 *t, u32 a, u32 b, u32 c)
{
	u32 v0 = 0, v2 = 0, x;

	REG8(G) = 0x25;
	REG8(G + 2) = t[2];
	REG8(G + 3) = t[3];
	REG8(G + 4) = t[4];
	REG8(G + 1) = 3;
	REG8(QB - 16 + q) = t[4];
	REG32(QB + 4 * q) = 1;
	x = REG8(BSS_APMODE + q) - 16;
	if (x <= 12) {
		REG8(G + 5) = 0xC2;
		REG8(G + 6) = 3;
		if (a == 4 || a == 5) {
			v2 = a == 5;		/* stock keeps r2 across the call */
			v0 = ch_center(t[3], a) & 0xFF;
		}
		REG8(G + 7) = v2;
		REG8(G + 8) = v0;
		REG8(G + 9) = 0;
	}
	REG32(QB + 68 + 4 * q) = BSS_TABLE + 319 * q;
	mac_514_bits(1u << 27, 1);
	REG8(QB + 64) = t[3];
	REG8(QB + 65) = a;
	REG8(QB + 67) = b;
	REG8(QB + 66) = c;
	return QB + 64;
}

/* 0x99A4: primary channel -> centre channel for 40 MHz (bw 4) and 80 MHz
 * (bw 5); any other channel / width unchanged */
u32 ch_center(u32 ch, u32 bw)
{
	if (bw == 5) {
		if (ch >= 36 && ch <= 48 && !(ch & 3))
			return 42;
		if (ch >= 52 && ch <= 64 && !(ch & 3))
			return 58;
		if (ch == 100 || ch == 104 || ch == 108 || ch == 112)
			return 106;
		if (ch == 149 || ch == 153 || ch == 157 || ch == 161)
			return 155;
		return ch;
	}
	if (bw == 4) {
		if (ch >= 36 && ch <= 64 && !(ch & 3))
			return 38 + 8 * ((ch - 36) / 8);
		if (ch == 100 || ch == 104)
			return 102;
		if (ch == 108 || ch == 112)
			return 110;
		if (ch == 149 || ch == 153)
			return 151;
		if (ch == 157 || ch == 161)
			return 159;
	}
	return ch;
}

u32 tid_queue(u32 i)
{
	return REG8(0x1982C + i);
}

void ac_mark(u32 i)
{
	REG8(DATA_PATH + 194 + 4 + i) = 1;
}
