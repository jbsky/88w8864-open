/* bcn_ie.c - elements copied into the beacons and probe responses, open-source.
 * Template updates (then BSS i's beacon pointer + MAC 0x514 bit 27 kick):
 *   bcn_ie_set_a(i, src)  stock 0x9C6C  125 B to 0xC00B2C7A
 *   bcn_ie_clr_a(i)       stock 0x9C98  clear those 125 B
 *   bcn_ie_set_b(i, src)  stock 0x9CC4  70 B to 0xC00B4301 + 70 i
 *   bcn_ie_set_c(i, src)  stock 0x9CFC  253 B to 0xC00B4761 + 253 i
 * Element copies into a frame (return the bytes written, 0 if the element is empty):
 *   ie_cp_pwr_envelope(d)         stock 0x8928  element at 0xC00030E0
 *   ie_cp_rsn(d)         stock 0x8942  element at 0xC00B5749 (always)
 *   ie_2a_build(d)        stock 0x8958  element 42 (ERP) + 10 B from 0xC00B2C08
 *   ie_cp_csa(i, d)      stock 0x897C  element at 0xC00030D0 (byte 4 per BSS) if BSS i up
 *   ie_cp_pwr_constraint(d)         stock 0x89AC  element at 0xC0003086
 *   ie_cp_country(d)         stock 0x89C8  element at 0xC00B2C7A
 *   ie_cp_wsc_probe(i, d)   stock 0x8858  BSS i's 253-byte element block (u16 length +
 *                                    bytes) at 0xC00B4761 + 253 i into d
 *   ie_cp_wpa(d)      stock 0x887C  24 bytes from 0xC00B5731
 *   ie_cp_wsc_beacon(i, d)  stock 0x90CE  BSS i's 70-byte block (u16 length + bytes)
 *   ie_country_fix(b,p,n)  stock 0x9A58   BSS b up: patch element 37's byte 4
 */
#include "os.h"

static void bcn_kick(u32 i)
{
	REG32(BCN_PENDING + 4 * i) = BSS_TABLE + 319 * i;
	mac_514_bits(1u << 27, 1);
}

void bcn_ie_set_a(u32 i, const void *src)
{
	os_memcpy((void *)0xC00B2C7A, src, 125);
	bcn_kick(i);
}

void bcn_ie_clr_a(u32 i)
{
	os_memclr((void *)0xC00B2C7A, 125);
	bcn_kick(i);
}

void bcn_ie_set_b(u32 i, const void *src)
{
	os_memcpy((void *)(0xC00B4301 + 70 * i), src, 70);
	bcn_kick(i);
}

void bcn_ie_set_c(u32 i, const void *src)
{
	os_memcpy((void *)(0xC00B4761 + 253 * i), src, 253);
	bcn_kick(i);
}

static u32 ie_cp(void *d, const volatile u8 *p)
{
	if (!p[1])
		return 0;
	os_memcpy(d, (const void *)p, p[1] + 2);
	return p[1] + 2;
}

u32 ie_cp_pwr_envelope(void *d)
{
	return ie_cp(d, (const volatile u8 *)0xC00030E0);
}

u32 ie_cp_rsn(void *d)
{
	const volatile u8 *p = (const volatile u8 *)0xC00B5749;

	os_memcpy(d, (const void *)p, p[1] + 2);
	return p[1] + 2;
}

u32 ie_2a_build(volatile u8 *d)
{
	d[0] = 42;
	d[1] = 1;
	d[2] = REG32(0xC00030AC);
	os_memcpy((void *)(d + 3), (const void *)0xC00B2C08, 10);
	return REG8(0xC00B2C09) + 5;
}

u32 ie_cp_csa(u32 i, void *d)
{
	volatile u8 *p = (volatile u8 *)0xC00030D0;

	if (REG32(0xC00ACF64 + 4 * i) != 1)
		return 0;
	p[4] = REG8(0xC00ACF54 + i);
	os_memcpy(d, (const void *)p, p[1] + 2);
	return p[1] + 2;
}

u32 ie_cp_pwr_constraint(void *d)
{
	return ie_cp(d, (const volatile u8 *)0xC0003086);
}

u32 ie_cp_country(void *d)
{
	return ie_cp(d, (const volatile u8 *)0xC00B2C7A);
}

u32 ie_cp_wsc_probe(u32 i, void *d)
{
	volatile u16 *e = (volatile u16 *)(0xC00B4761 + 253 * i);

	if (!*e)
		return 0;
	os_memcpy(d, (const void *)((u32)e + 2), *e);
	return *e;
}

u32 ie_cp_wpa(void *d)
{
	os_memcpy(d, (const void *)0xC00B5731, 24);
	return 24;
}

u32 ie_cp_wsc_beacon(u32 i, void *d)
{
	volatile u16 *e = (volatile u16 *)(0xC00B4301 + 70 * i);

	if (!*e)
		return 0;
	os_memcpy(d, (const void *)((u32)e + 2), *e);
	return *e;
}

void ie_country_fix(u32 b, volatile u8 *p, s32 n)
{
	s32 o = 0;

	if (W(0xC00ACF64 + 4 * b) != 1)
		return;
	while (o < n) {
		if (p[0] == 37) {
			p[4] = REG8(0xC00ACF54 + b);
			return;
		}
		o += 2 + p[1];
		p += 2 + p[1];
	}
}
