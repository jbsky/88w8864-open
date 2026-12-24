/* macstop.c - MAC stop / firmware re-entry, CAU chain gates, open-source.
 *   tx_pause_drain()  stock 0xF380   pause the TX queues (MAC 0xA824 / 0xA644 /
 *       0xA2D4), wait up to 1000 ms for the engine (0xA8D8 bit 28), rewind the
 *       queue pointers, MAC 0xA800 = 2
 *   fw_reenter()      stock 0x12376  quiesce (host interrupt mask, CPU-to-host
 *       doorbells, 0xB0000204 = 0x82, radio off, TX drain) and go back to the
 *       boot ROM (rom_reenter, stock 0x40C)
 *   cau_chain_gate()  stock 0x10E48  register 0xA04 |= 15, then bit 5 clear /
 *       bit 4 set on the four chains (0xA04 / 0xB04 / 0xC04 / 0xD04)
 */
#include "os.h"

void tx_pause_drain(void)
{
	u32 n = 1000;

	MAC(0x824) |= 4;
	MAC(0x644) &= ~1u;
	MAC(0x2D4) |= 0x30;
	while (MAC(0x8D8) & (1u << 28)) {
		if (!n)
			break;
		n--;
		delay1k();
	}
	MAC(0x40) = MAC(0x44);
	MAC(0x48) = MAC(0x4C);
	MAC(0x50) = MAC(0x54);
	MAC(0x58) = MAC(0x5C);
	MAC(0x60) = MAC(0x64);
	MAC(0x68) = MAC(0x6C);
	MAC(0x70) = MAC(0x74);
	MAC(0x78) = MAC(0x7C);
	MAC(0x14) = MAC(0x10);
	MAC(0x800) = 2;
}

void fw_reenter(void)
{
	REG32(0x80002000) &= ~0x200000u;
	REG32(0x80000C24) = 0;
	REG32(0x9000800C) = 0xFFFFF;
	REG32(0x80000C1C) = 0;
	REG32(0xB0000204) = 0x82;
	mac_radio_en(0);
	tx_pause_drain();
	rom_reenter();
}

void cau_chain_gate(void)
{
	u32 k;

	cau_orr8(0xA04, 15);
	for (k = 0; k < 4; k++)
		cau_bic(0xA04 + 0x100 * k, 32);
	for (k = 0; k < 4; k++)
		cau_orr8(0xA04 + 0x100 * k, 16);
}
