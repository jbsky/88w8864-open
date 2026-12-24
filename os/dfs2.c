/* dfs2.c - radar detection over the pulse report, open-source.
 *   dfs_detect(st)   stock 0x169A6  walk the 10 pulse records at SQRAM 0xC00BAB2C
 *                    (64 B each, write index MAC 0xF90), copy their headers to
 *                    0xC00BADAC, classify widths / PRIs per regulatory domain;
 *                    returns 1 on radar.  Counters in the DFS state 0xC0004DD0:
 *                    +8 detections, +12 chirp hits, +16 pattern hits, +20 misses.
 */
#include "os.h"

#define D32(o)          REG32(DFS_STATE + (o))
#define PULSES          0xC00BAB2Cu
#define HDRS            0xC00BADACu

u32 dfs_detect(void *st)
{
	u8 cnt[8] = { 0 };
	u32 det = 0, chirp = 0, maxw = 0, minw = 0xFF, n = 0, thr = 0, need = 0, i, k;

	ROM_MEMCLR(HDRS, 80);
	switch (D32(28)) {
	case 1:
		need = 4, thr = 1;
		break;
	case 2:
		need = 4, thr = 3;
		break;
	case 3:
		if (ST32(st, 0x120) - 52 <= 12)
			need = 2, thr = 11;
		else if (ST32(st, 0x120) - 100 <= 40)
			need = 4, thr = 1;
		break;
	}
	D32(24) = MAC(0xF90);
	for (i = 0; i < 10; i++) {
		volatile u8 *e;

		if ((D32(24) & ~0x400u) == i && i) {
			D32(24) = MAC(0xF90);
			if ((D32(24) & ~0x400u) == i)
				break;
		}
		os_memcpy((void *)(HDRS + 8 * i), (const void *)(PULSES + 64 * i), 8);
		e = (volatile u8 *)(PULSES + 64 * i);
		if (!(e[0] & 1))
			continue;
		if (e[2] < 2)
			e[2] = 2;
		if (e[2] >= maxw)
			maxw = e[2];
		if (e[2] <= minw)
			minw = e[2];
		if (e[7] != 0xFF)
			dfs_classify(e[7] * REG8(DFS_STATE), e[2], cnt, st);
		if ((e[0] & 2) && (e[0] & 4) && dfs_width_class(e[2], e[2], 1, st) != 0xFFFF) {
			chirp = 1;
			n = (n + 1) & 0xFF;
		}
	}
	if (chirp) {
		u32 v = D32(12) + 1;

		D32(12) = v;
		if (n >= thr) {
			D32(12) = v + n;	/* the register, not a re-read */
			det = 1;
		}
	} else if (dfs_width_class(maxw, minw, 0, st) != 0xFFFF) {
		for (k = 0; k < 7; k++)
			if (cnt[k] >= need) {
				D32(16) += 1;
				det = 1;
				break;
			}
	}
	if (det == 1)
		D32(8) += 1;
	else
		D32(20) += 1;
	return det;
}
