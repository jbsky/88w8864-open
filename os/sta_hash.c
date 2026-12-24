/* sta_hash.c - stations by MAC address, open-source.
 *   sta_hash_find(mac, pe, pidx)   stock 0x7D18  station hash table lookup: 64
 *                                  buckets at 0x20204 keyed by a hash of MAC
 *                                  bytes 2..5; *pidx = bucket, *pe = entry (or
 *                                  the last one); 0 = found, 6 = not found
 *   mac_ctx_init()                 stock 0x757C  clear the MAC context 0x1EB2C
 *                                  (keeping two words) and its pools
 *   sta_find_ctx(mac)     stock 0x7EE8  station context of a MAC (hash entry + 16) or 0
 */
#include "os.h"

#define BKT     (0x201ECu + 24)

u32 sta_hash_find(const volatile u8 *mac, volatile u32 *pe, volatile u32 *pidx)
{
	u32 x, e, i;

	os_memcpy(&x, (const void *)(mac + 2), 4);

	x += ~(x << 15);
	x ^= x >> 10;
	x += x << 3;
	x ^= x >> 6;
	x += ~(x << 11);
	x ^= x >> 16;
	i = x & 63;
	*pidx = i;
	e = REG32(BKT + 4 * i);
	*pe = e;
	if (e < BKT + 0x100) {
		REG32(BKT + 4 * *pidx) = 0;
		return 6;
	}
	for (;;) {
		if (!os_memcmp((const volatile u8 *)(e + 16), mac, 6))
			return 0;
		e = REG32(*pe + 8);
		if (!e)
			return 6;
		*pe = e;
	}
}

void mac_ctx_init(void)
{
	u32 a = REG32(MAC_CTX + 0x134), b = REG32(MAC_CTX + 0x118), i;

	ROM_MEMCLR(MAC_CTX, 0xBE4);
	ROM_MEMCLR(0x1F710, 0x38);
	os_aeabi_memset((void *)(0x20068 + 32), 0x40, 0xFF);
	for (i = 0; i < 8; i++) {
		REG32(0x20068 - 32 + 4 * i) = 0;
		REG32(0x20068 + 4 * i) = 0;
	}
	REG8(0x18D01) = 0;
	REG8(0x18D00) = 0;
	REG8(0x18D02) = 0;
	REG8(0x18D03) = 0;
	ROM_MEMCLR(0x1F710 + 56, 0x100);
	REG32(MAC_CTX + 0x188) = 0x1F710 + 56;
	ROM_MEMCLR(0x1F848, 0x800);
	for (i = 0; i < 8; i++)
		REG32(MAC_CTX + 0x1AC + 4 * i) = 0x1F848 + 256 * i;
	REG32(MAC_CTX + 0x134) = a;
	REG32(MAC_CTX + 0x118) = b;
}

u32 sta_find_ctx(const volatile u8 *mac)
{
	u32 e = 0, i;

	if (sta_hash_find(mac, &e, &i))
		return 0;
	return e + 16;
}
