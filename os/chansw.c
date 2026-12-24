/* chansw.c - channel switch, open-source.
 *   chan_switch()   stock 0x11796  radio off, pause the TX queues (MAC 0xA824 /
 *       0xA644 / 0xA2D4), wait up to 1000 ms for the TX engine to drain (MAC
 *       0xA8D8 bit 18), run the channel radio sequence (rf_chan), resume, then
 *       reload the per-chain RSSI offsets from the board table (bd_l1) and their
 *       average (signed /4) at 0x1C5CC.  Returns 1.
 */
#include "os.h"

u32 chan_switch(void)
{
	u32 n = 1000, save, k, j;

	irq_save();
	mac_radio_en(0);
	MAC(0x824) |= 4;
	save = MAC(0x644);
	MAC(0x644) = MAC(0x644) & ~1u;
	MAC(0x2D4) |= 0x30;
	while (MAC(0x8D8) & (1u << 18)) {
		if (!n)
			break;
		n--;
		delay1k();
	}
	REG32(RADIO_STATE + 224) = 0;
	rf_chan((void *)RADIO_STATE);
	MAC(0x2D4) &= ~0x30u;
	MAC(0x644) = save;
	mac_radio_en(1);
	os_memclr((void *)RSSI_OFFSETS, 20);
	for (k = 0; k < 4; k++)
		bd_l1(REG32(CUR_BAND), REG32(RADIO_STATE + 288), (void *)(RSSI_OFFSETS + 4 * k), k);
	for (j = 0; j < 4; j++) {
		s32 x;

		for (k = 0; k < 4; k++)
			REG8(RSSI_OFFSETS + 16 + j) = REG8(RSSI_OFFSETS + 16 + j) + REG8(RSSI_OFFSETS + 4 * k + j);
		x = (signed char)REG8(RSSI_OFFSETS + 16 + j);
		REG8(RSSI_OFFSETS + 16 + j) = (x + (s32)((u32)(x >> 31) >> 30)) >> 2;
	}
	irq_restore();
	return 1;
}
