/* rf_board.c - board callbacks of the radio state struct, open-source.
 * Stock installs them at st+0x100.. ; the init path uses two:
 *   board_rf_tbl(st)   st+0x110 (stock 0x16E92): extra regfile table
 *   board_cau_tbl(st)  st+0x114 (stock 0x16F5E): extra CAU table
 * by band, width (0 20 / 1 40 / 2, 3 / 4 80 MHz) and st16[0x18].
 * Returns the address of a table in the stock data area, or 0.
 */
#include "os.h"

const void *board_rf_tbl(void *st)
{
	u32 band = ST32(st, ST_BAND), w = ST32(st, ST_WIDTH);
	u32 f18 = ST16(st, 0x18);

	if (band) {
		switch (w) {
		case 4: return TBL(0x19D0A);
		case 1: return f18 ? TBL(0x19D06) : TBL(0x19CE2);
		case 0: return f18 ? 0 : TBL(0x19CBE);
		case 2: return TBL(0x19D1E);
		case 3: return TBL(0x19D22);
		default: return 0;
		}
	}
	if (w == 1)
		return f18 ? TBL(0x19CFE) : TBL(0x19C86);
	if (w == 0 && !f18)
		return TBL(0x19C9E);
	return 0;
}

const void *board_cau_tbl(void *st)
{
	u32 band = ST32(st, ST_BAND), w = ST32(st, ST_WIDTH);
	static const u32 t5[5] = { 0x1A64E, 0x1A6FE, 0x1A8F6, 0x1A912, 0x1A7AE };
	static const u32 t24[4] = { 0x1A4E6, 0x1A596, 0x1A646, 0x1A64A };

	if (band)
		return w <= 4 ? TBL(t5[w]) : 0;
	return w <= 3 ? TBL(t24[w]) : 0;
}
