/* cau_init.c - 88W8864 CAU serial interface bring-up, open-source.
 *
 *   cau_serial_init()   stock 0xE988, called once at boot (from 0xE292)
 *   before any other CAU access in serial mode: selects bus mode 3, programs
 *   the serial interface control register 0xB0000208 = 0x402 | speed << 6
 *   (speed 2 -> 0x482), pulses the data port 0xAB, 0, 1, waits for the
 *   interface (0x208 bit 10, at most 10000 polls) and the bus, and keeps the
 *   byte read back from the data port.
 * Globals (stock, next to the bus mode 0x187A8): 0x187AC speed, 0x187B0
 * read-back byte.
 */
#include "os.h"

#define CAU_SPEED	0x000187ACu
#define CAU_ACK		0x000187B0u
#define CAU_CTRL	0xB0000208u
#define CAU_DATA	0xB0000224u

void cau_serial_init(void)
{
	u32 v, n = 10000;

	REG32(CAU_SPEED) = 2;
	cau_mode(3);
	v = REG32(CAU_SPEED);
	REG32(CAU_CTRL) = 0x402 | (v << 6);
	REG32(CAU_DATA) = 0xAB;
	if (v == 3)
		REG32(CAU_DATA) = 0;
	REG32(CAU_DATA) = 0;
	REG32(CAU_DATA) = 1;
	v = REG32(CAU_DATA) & 0xFF;
	do
		n--;
	while ((REG32(CAU_CTRL) & 0x400) && n);
	cau_wait();
	REG32(CAU_ACK) = v;
}
