/* os.h - shared declarations for the C modules of the open-source 88W8864
 * firmware.  The radio state struct is used through offsets (layout from the
 * stock code); tables still in the stock data area are referenced by address
 * (documented register data). */
#ifndef OS_H
#define OS_H
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef signed short s16;
typedef signed int s32;

#define ST32(st, off)   (*(volatile u32 *)((u8 *)(st) + (off)))
#define ST16(st, off)   (*(volatile u16 *)((u8 *)(st) + (off)))
#define REG32(a)        (*(volatile u32 *)(a))
#define REG16(a)        (*(volatile u16 *)(a))
#include "map.h"
#define REG8(a)         (*(volatile u8 *)(a))
/* the same, short */
#define W(a)            REG32(a)
#define H(a)            REG16(a)
#define B(a)            REG8(a)
#define TBL(a)          ((const void *)(a))
/* call a stock function not yet replaced */
#define STOCK(addr, type) ((type)((addr) | 1))

/* radio state struct fields */
#define ST_CHAINS16     0x0A    /* u16: number of RF chains (>= 2: chains C/D) */
#define ST_FREQ         0xE0
#define ST_BAND         0xE4    /* 0 = 2.4 GHz, 1 = 5 GHz */
#define ST_WIDTH        0xE8    /* 0 = 20, 1 = 40, 4 = 80 MHz */
#define ST_CB_CAUTBL    0x114   /* board callback: extra CAU table or 0 */

typedef long long s64;
typedef unsigned long long u64;

#define ST_ANT          0x50    /* antenna / chain mask (1..14) */
#define ST_CH           0x120   /* channel number */
#define ST_CB_80M       0xFC    /* non-zero: board needs the extra 80 MHz table */

/* test builds (-DOS_BOUNDED): every hardware poll gives up after a limit,
 * recording the first timed-out site id at SQRAM 0xC0006130 (count at
 * 0xC0006134); TRACE(k) keeps the last 4 steps reached at 0xC0006138. */
#ifndef OS_DIAG
#define OS_DIAG 0xC0006130u	/* SQRAM; stock builds must use 0xC0061100 */
#endif
#define POLL_GUARD(n, id, lim)  ((void)(n))
#define TRACE(k)        do { } while (0)

/* loads from an address that may be odd: a single instruction, as in the stock */
static inline u32 ld32u(u32 p)
{
	u32 v;

	__asm__ volatile("ldr %0, [%1]" : "=r"(v) : "r"(p) : "memory");
	return v;
}

static inline u32 ld16u(u32 p)
{
	u32 v;

	__asm__ volatile("ldrh %0, [%1]" : "=r"(v) : "r"(p) : "memory");
	return v;
}

/* w with its n bits from lsb replaced by v */
static inline u32 bf(u32 w, u32 v, u32 lsb, u32 n)
{
	u32 m = ((1u << n) - 1) << lsb;

	return (w & ~m) | ((v << lsb) & m);
}

/* q rounded up to a multiple of 4 */
static inline u32 up4(u32 q)
{
	return (q & 3) ? q + 4 - (q & 3) : q;
}

/* halfword + 106 of a frame, that nothing else uses: encrypted by the host */
#define FR_CRYPTED	0xA55Au

#include "api.h"
#endif
