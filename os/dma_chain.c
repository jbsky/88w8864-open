/* dma_chain.c - DMA kick and CAU band tables, open-source.
 *   dma_chain_kick()     stock 0x5354  build the current 1320-byte DMA chain of
 *                                      0xC00051E0 (split at the ring end / the
 *                                      size limit), start DMA channel 0 on it,
 *                                      host interrupt 1, count its bytes
 *   cau_band_tables(st)  stock 0x16EEE 2.4 GHz CAU tables by width and the
 *                                      0xF4 mode (48 / 64)
 *   rf_tbl_sel(st)       stock 0x16F5E RF table of (band, width), 0 if none
 */
#include "os.h"

void dma_chain_kick(void)
{
	u32 e = DMA_CHAINS + 1320 * W(DMA_CHAIN_HALF), n = DMA_CHAINS + 1320 * W(DMA_CHAIN_HALF) + 296;
	u32 a = W(e), b = W(e + 12);

	if (a > b) {
		W(e + 8) = (a - b) | 0x20000;
		b = W(e + 12);
		W(e + 12) = n;
		W(e + 16) = b;
		W(e + 20) = 0;
	} else {
		u32 lim;

		W(e + 12) = n;
		W(e + 16) = b;
		W(e + 8) = (W(e + 8) & ~0x30000u) | 0x20000;
		lim = W(0xC0005C30 + 4 * W(TX_QUEUE_PICKED) - 4);
		if (a > lim) {
			u32 x = W(e + 28), y = W(e + 32);

			W(e + 24) = (a - lim) | 0x20000;
			W(e + 28) = y;
			W(e + 32) = x;
		} else {
			W(e + 20) = 0;
		}
	}
	dma_start(0, e + 8);
	hif_c2c_set(1);
	W(DATA_PATH + 44) += W(e + 4);
}

#define T(a)    cau_tbl_load((const volatile u16 *)(a))

void cau_band_tables(void *st)
{
	u32 w, x;

	if (ST32(st, 0xE4) != 1)
		return;
	T(0x19ADA);
	w = ST32(st, 0xE8);
	if (w == 1)
		T(0x19BBE);
	else if (w == 4)
		T(0x19BE2);
	x = ST32(st, 0xF4);
	if (x == 48) {
		T(0x19C06);
		w = ST32(st, 0xE8);
		if (w == 1)
			T(0x19C1E);
		else if (w == 4)
			T(0x19C22);
	} else if (x == 64) {
		T(0x19C2E);
		w = ST32(st, 0xE8);
		if (w == 1)
			T(0x19C3E);
		else if (w == 4)
			T(0x19C4E);
	}
}

u32 rf_tbl_sel(void *st)
{
	u32 b = ST32(st, 0xE4), w = ST32(st, 0xE8);

	if (b) {
		switch (w) {
		case 4: return 0x1A7AE;
		case 0: return 0x1A64E;
		case 1: return 0x1A6FE;
		case 2: return 0x1A8F6;
		case 3: return 0x1A912;
		}
		return 0;
	}
	switch (w) {
	case 0: return 0x1A4E6;
	case 1: return 0x1A596;
	case 2: return 0x1A646;
	case 3: return 0x1A64A;
	}
	return 0;
}
