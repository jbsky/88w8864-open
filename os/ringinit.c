/* ringinit.c - host DMA ring descriptors init (stock 0x54E0), open-source.
 * Four rings, each: struct fields + a descriptor array of (flags word,
 * buffer address) pairs closed by an end marker; then the MAC queue ring
 * registers (mq_timer_set).  Table-driven to fit the freed stock body;
 * the store order is the stock one.
 */
#include "os.h"

struct fld { u32 off, val; };		/* natural alignment: no unaligned ITCM data reads */

static const struct fld t0[] = {
	{ 0x24, 1 }, { 0x28, 0xC0081288 }, { 0x3C, 0 }, { 0x40, 0x1000 }, { 0x30, 0x1050 },
	{ 0x34, 4 }, { 0x44, 0 }, { 0x38, RX_RINGS - 0xFF0 }, { 0x2C, 0x640 } };
static const struct fld t1[] = {
	{ 0x6C, 3 }, { 0x70, 0xC0083598 }, { 0x74, 0x200 }, { 0x78, 0x1050 }, { 0x84, 0 },
	{ 0x88, 0x1000 }, { 0x8C, 0 }, { 0x7C, 0x26 }, { 0x80, 0xC00A8328 } };
static const struct fld t2[] = {
	{ 0x48, 2 }, { 0x4C, 0xC007F938 }, { 0x60, 0 }, { 0x64, 0x1000 }, { 0x54, 0x1050 },
	{ 0x58, 4 }, { 0x68, 0 }, { 0x5C, 0xC00A82E8 }, { 0x50, 0x300 } };
static const struct fld t3[] = {
	{ 0x00, 0 }, { 0x04, 0xC0088FE8 }, { 0x08, 0x100 }, { 0x18, 0 }, { 0x1C, 0x1000 },
	{ 0x20, 0 }, { 0x10, 0x1D4 }, { 0x14, 0xC00A8458 }, { 0x0C, 0x2000 } };

struct ring { const struct fld *t; u32 d, n, flags, buf, step, last; };

static const struct ring rings[4] = {
	{ t0, RX_RINGS - 0xFF0, 3, 0x80006400, 0xC0081288, 0x640, 0x80010500 },
	{ t1, 0xC00A8328, 0x25, 0x80002000, 0xC0083598, 0x200, 0x80010500 },
	{ t2, 0xC00A82E8, 3, 0x80003000, 0xC007F938, 0x300, 0x80010500 },
	{ t3, 0xC00A8458, 0x1D3, 0x80001000, 0xC0088FE8, 0x100, 0x80020000 } };

void ring_init(void)
{
	u32 k, i, buf;

	for (k = 0; k < 4; k++) {
		const struct ring *g = &rings[k];

		for (i = 0; i < 9; i++)
			REG32(RX_RINGS + g->t[i].off) = g->t[i].val;
		buf = g->buf;
		for (i = 0; i < g->n; i++) {
			REG32(g->d + 8 * i) = g->flags;
			REG32(g->d + 8 * i + 4) = buf;
			buf += g->step;
		}
		REG32(g->d + 8 * i) = g->last;
		REG32(g->d + 8 * i + 4) = buf;
	}
	mq_timer_set(1, 0xC00A8308, 4);
	mq_timer_set(3, 0xC00A8328, 0x26);
	mq_timer_set(2, 0xC00A82E8, 4);
	mq_timer_set(0, 0xC00A8458, 0x1D4);
}
