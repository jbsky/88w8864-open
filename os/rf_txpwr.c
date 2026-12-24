/* rf_txpwr.c - 88W8864 per-channel TX power limits from the host data,
 * open-source.
 *
 *   ch_freq(ch, band, &mhz)        stock 0x14A1C  channel -> MHz
 *   ch_mhz(band, ch)               stock 0x14B2C
 *   pwr_rng_get(i, dst, set)       stock 0x17530  22-byte frequency range i of
 *                                                 host table 0x1CE7C (valid
 *                                                 bits at +0x268 + set)
 *   pwr_band_idx(band, ch, set)    stock 0x14B52  index of the range holding
 *                                                 the channel, 0xFF if none
 *   pwr_lim_get(i, dst)            stock 0x17A1C  8 limit bytes of entry i of
 *                                                 host table 0x1E6BC (valid
 *                                                 bits at +0x38)
 *   rf_txpwr_lim(st, dst)          stock 0x18028  4 limit bytes for st's
 *                                                 channel (first or second
 *                                                 half by sub-band), 0 if none
 * The tables are filled by host commands (stock 0x17B48 at boot).
 */
#include "os.h"

u32 ch_freq(u32 ch, u32 band, u16 *mhz)
{
	u32 f = 5 * ch;				/* MHz above the band's channel 0 */

	if (ch == 14)
		f = 2484;			/* 2.4 GHz channel 14: off the 5 MHz grid */
	else if (ch < 14 && band == 0)
		f += 2407;
	else if ((ch <= 16 && band == 1) || ch < 0xA6)
		f += 5000;
	else
		f += 4000;			/* 4.9 GHz channels 166 and up */
	*mhz = f;
	return 1;
}

u32 ch_mhz(u32 band, u32 ch)
{
	u16 f;

	ch_freq(ch, band, &f);
	return f;
}

u32 pwr_rng_get(u32 i, void *dst, u32 set)
{
	if (i >= 7 || !(REG8(BOARD_RANGES + 0x268 + set) & (1u << i)))
		return 0;
	os_memcpy(dst, (const void *)(BOARD_RANGES + 88 * i + 22 * set), 22);
	return 1;
}

u32 pwr_band_idx(u32 band, u32 ch, u32 set)
{
	u16 r[12];
	u32 f = ch_mhz(band, ch), i;

	for (i = 0; i < 7; i++)
		if (pwr_rng_get(i, r, set) && r[0] <= f && r[1] >= f)
			return i;
	return 0xFF;
}

u32 pwr_lim_get(u32 i, u8 *dst)
{
	const u8 *s = (const u8 *)(BOARD_LIMITS + 8 * i);
	u32 k;

	if (i >= 7 || !(REG8(BOARD_LIMITS + 0x38) & (1u << i)))
		return 0;
	for (k = 0; k < 8; k++)
		dst[k] = s[k];
	return 1;
}

u32 rf_txpwr_lim(void *st, void *dst)
{
	u8 lim[8];
	u32 i = pwr_band_idx(ST32(st, ST_BAND), ST32(st, ST_CH) & 0xFF, 0);
	u32 ch = ST32(st, ST_CH);
	int hi;

	if (!pwr_lim_get(i, lim) || i >= 6)
		return 0;
	switch (i) {
	case 0:
	case 1:
		hi = ch >= 10;
		break;
	case 2:
		if (ch - 0xB7 <= 0xD)
			hi = 0;
		else if (ch - 7 <= 9)
			hi = 1;
		else
			return 0;
		break;
	case 3:
		if (ch - 0x24 <= 0xC)
			hi = 0;
		else if (ch - 0x34 <= 0xC)
			hi = 1;
		else
			return 0;
		break;
	case 4:
		if (ch - 0x64 <= 0x14)
			hi = 0;
		else if (ch - 0x7C <= 0x10)
			hi = 1;
		else
			return 0;
		break;
	default:
		if (ch - 0x95 <= 4)
			hi = 0;
		else if (ch - 0x9D <= 9)
			hi = 1;
		else
			return 0;
		break;
	}
	os_memcpy(dst, lim + 4 * hi, 4);
	return 1;
}
