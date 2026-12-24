/* ratetab.c - the data-rate tables the firmware computes with (kb/s), built at boot from the
 * 802.11 parameters instead of being loaded with the image (data1d-b).
 *
 *   HT_KBPS[mcs][4]   0x19260, MCS 0..23: 20 MHz long GI, 20 MHz short GI, 40 MHz long GI,
 *                     40 MHz short GI (rows 24..32 stay zero); read by rt_kbps (rate.c)
 *   LEG_KBPS[14]      0x19470, legacy rates in the host's rate index order; read by rt_kbps
 *   MAC_RT[63][12]    0x194A8, MAC rate table 1 (rt_hw_tbl_load copies it into the MAC; rt_kbps,
 *                     rt_rate_kbps read it): rows 0..29 VHT (Nss 1..3 x MCS 0..9), rows 30..62
 *                     HT MCS 0..32; per row three (u16 Ndbps, u8 flags) for 20 / 40 / 80 MHz
 *   (OS_RATESETS, data1d-g)
 *   LEG_SLOT[14]      0x18D0C: statistics slot of each legacy rate, 802.11 rates only (0xFF for
 *                     22 and 72 Mb/s); ratectl
 *   LEG_HALF[14]      0x18D90: legacy rates in 500 kb/s units; HT_HALF[16][2] 0x18DAC: HT MCS 0..15
 *                     long-GI rates in 500 kb/s units, 20 / 40 MHz; edca_adapt (csa.c)
 *   LEG_PAIRS         0x18FE4: (rate code, index) pairs ending with 0xFF; rate.c
 *   TID_QUEUE[8]      0x1982C: (tid + 4) & 7; tid_queue
 *   TID_MASK[8]       0x19834: MAC BA queue enable bits of a TID, 0x14 << (tid - 1), 0 for tid 0;
 *                     ba_qmap
 *   RESP_HT[8], RESP_VHT[10]  0x19220 / 0x19230: legacy rate index of the non-HT reference rate
 *                     of each HT / VHT MCS (802.11-2016 10.7.6.5: same modulation and coding)
 *   RESP_LEG[14]      0x19244: control response rate index of each legacy rate (highest
 *                     mandatory rate of the same family not above it: DSSS/CCK 1, 2, 5.5,
 *                     11 Mb/s; OFDM 6, 12, 24 Mb/s); rt_tbl2_load writes MAC table 2 from them
 *                     (its template 0x19218 stays zero: put() overwrites every field of it)
 *
 * HT (IEEE 802.11-2016, 19.5): Ndbps = Nsd x Nbpscs x R x Nss, Nsd 52 (20 MHz) / 108 (40 MHz),
 * symbol 4 us (long GI) / 3.6 us (short GI): kb/s = Ndbps x 250, or floor(Ndbps x 2500 / 9).
 * Legacy: 802.11 rate codes (500 kb/s units) in the order of the driver's mwl_rates_24 (1, 2,
 * 5.5, 11, 22, 6 .. 54 Mb/s), then code 144 (72 Mb/s) at index 13, kept from the firmware's
 * legacy index space (the driver never selects it).
 */
#include "os.h"

#define HT_KBPS		((volatile u32 *)0x19260)
#define LEG_KBPS	((volatile u32 *)0x19470)

/* Nbpscs x R x 2 of HT MCS 0..7, one nibble each: BPSK 1/2, QPSK 1/2, QPSK 3/4, 16-QAM 1/2,
 * 16-QAM 3/4, 64-QAM 2/3, 64-QAM 3/4, 64-QAM 5/6 */
#define HT_BITS2	0xA9864321u

static u32 div9(u32 x)			/* no libgcc: x / 9 by reciprocal multiplication */
{
	return (u32)(((u64)x * 0x38E38E39u) >> 33);
}

static u32 leg_code(u32 i)		/* 802.11 rate code, 500 kb/s units */
{
	switch (i) {
	case 0: return 2;		/* DSSS / CCK: 1, 2, 5.5, 11 Mb/s */
	case 1: return 4;
	case 2: return 11;
	case 3: return 22;
	case 4: return 44;		/* 22 Mb/s (PBCC) */
	case 5: return 12;		/* OFDM: 6, 9, 12, 18, 24, 36, 48, 54 Mb/s */
	case 6: return 18;
	case 7: return 24;
	case 8: return 36;
	case 9: return 48;
	case 10: return 72;
	case 11: return 96;
	case 12: return 108;
	default: return 144;		/* index 13: 72 Mb/s */
	}
}

#define MAC_RT		((volatile u8 *)MAC_RATES)

/* Nbpscs x R x 6 of VHT MCS 0..9 (HT MCS 0..7 = the first eight), one byte each */
static u32 bits6(u32 m)
{
	switch (m) {
	case 0: return 3;		/* BPSK 1/2 */
	case 1: return 6;		/* QPSK 1/2 */
	case 2: return 9;		/* QPSK 3/4 */
	case 3: return 12;		/* 16-QAM 1/2 */
	case 4: return 18;		/* 16-QAM 3/4 */
	case 5: return 24;		/* 64-QAM 2/3 */
	case 6: return 27;		/* 64-QAM 3/4 */
	case 7: return 30;		/* 64-QAM 5/6 */
	case 8: return 36;		/* 256-QAM 3/4 */
	default: return 40;		/* 256-QAM 5/6 */
	}
}

static u32 div6(u32 x)
{
	return (u32)(((u64)x * 0xAAAAAAABu) >> 34);
}

/* Ndbps (802.11-2016 19.5 / 21.5): data subcarriers 52 / 108 / 234 for 20 / 40 / 80 MHz */
static u32 ndbps(u32 bw, u32 m, u32 nss)
{
	u32 nsd = bw == 0 ? 52 : bw == 1 ? 108 : 234;

	return div6(nsd * bits6(m) * nss);
}

/* Flag byte of a MAC rate entry.  Its meaning is not known: the rules below are Marvell's
 * parameters, recovered by fitting the stock firmware's table (all 189 entries reproduced) -
 * high nibble: VHT by data bits per symbol (< 52: 5, < 78: 7, < 104: 8, else 9); HT the larger
 * of a per-modulation step (5 7 7 9 9 9 9 9 for MCS 0..7) and a per-stream floor (5 5 7 9);
 * an invalid entry (Ndbps written as 1) takes the per-modulation step; low nibble 1 + Ndbps /
 * 2340. */
static u32 mod_step(u32 m)
{
	return m == 0 ? 5 : m < 3 ? 7 : 9;
}

static u32 vht_flags(u32 v)
{
	u32 hi = v < 52 ? 5 : v < 78 ? 7 : v < 104 ? 8 : 9, lo = 1;

	while (v >= 2340) {		/* 1 + v / 2340, no divide */
		v -= 2340;
		lo++;
	}
	return hi << 4 | lo;
}

static void mac_rt_put(u32 row, u32 col, u32 v, u32 flags)
{
	volatile u8 *e = MAC_RT + 12 * row + 3 * col;

	e[0] = v;
	e[1] = v >> 8;
	e[2] = flags;
}

static void mac_rate_rows_build(void)
{
	u32 nss, m, bw, k;

	for (nss = 1; nss <= 3; nss++)			/* VHT */
		for (m = 0; m < 10; m++)
			for (bw = 0; bw < 3; bw++) {
				u32 row = 10 * (nss - 1) + m, v = ndbps(bw, m, nss);

				if (bw == 2 && nss == 3 && m == 6)	/* not a valid VHT rate */
					mac_rt_put(row, bw, 1, mod_step(m) << 4 | 1);
				else
					mac_rt_put(row, bw, v, vht_flags(v));
			}
	for (k = 0; k < 32; k++) {			/* HT MCS 0..31 */
		u32 floor = k < 16 ? 5 : k < 24 ? 7 : 9, hi = mod_step(k & 7);
		u32 f = (hi > floor ? hi : floor) << 4 | 1;

		mac_rt_put(30 + k, 0, ndbps(0, k & 7, (k >> 3) + 1), f);
		mac_rt_put(30 + k, 1, ndbps(1, k & 7, (k >> 3) + 1), f);
		mac_rt_put(30 + k, 2, 1, hi << 4 | 1);		/* no 80 MHz HT */
	}
	mac_rt_put(62, 0, 1, 0x51);			/* MCS 32: 40 MHz duplicate BPSK 1/2 only, */
	mac_rt_put(62, 1, 24, 0x51);			/* 6 Mb/s = 24 bits per symbol */
	mac_rt_put(62, 2, 1, 0x51);
}

#define RESP_HT		((volatile u16 *)0x19220)
#define RESP_VHT	((volatile u16 *)0x19230)
#define RESP_LEG	((volatile u16 *)0x19244)

static u32 leg_index(u32 code)		/* legacy rate index of an 802.11 rate code */
{
	u32 i;

	for (i = 0; i < 13 && leg_code(i) != code; i++)
		;
	return i;
}

/* non-HT reference rate (802.11 code) of MCS m: the OFDM rate of the same modulation and
 * coding; 64-QAM 5/6 and 256-QAM have none above 54 Mb/s */
static u32 ref_code(u32 m)
{
	switch (m) {
	case 0: return 12;		/* BPSK 1/2: 6 Mb/s */
	case 1: return 24;		/* QPSK 1/2: 12 */
	case 2: return 36;		/* QPSK 3/4: 18 */
	case 3: return 48;		/* 16-QAM 1/2: 24 */
	case 4: return 72;		/* 16-QAM 3/4: 36 */
	case 5: return 96;		/* 64-QAM 2/3: 48 */
	default: return 108;		/* 64-QAM 3/4 and above: 54 */
	}
}

static u32 mandatory(u32 code)
{
	return code == 2 || code == 4 || code == 11 || code == 22 || code == 12 || code == 24 || code == 48;
}

static void resp_tables_build(void)
{
	u32 i, j;

	for (i = 0; i < 8; i++)
		RESP_HT[i] = leg_index(ref_code(i));
	for (i = 0; i < 10; i++)
		RESP_VHT[i] = leg_index(ref_code(i));
	for (i = 0; i < 14; i++) {		/* same family: DSSS / CCK / PBCC 0..4, OFDM 5.. */
		u32 best = i < 5 ? 0 : 5, c = leg_code(i);

		for (j = best; j < (i < 5 ? 5u : 14u); j++)
			if (mandatory(leg_code(j)) && leg_code(j) <= c && leg_code(j) >= leg_code(best))
				best = j;
		RESP_LEG[i] = best;
	}
}

static void rate_sets_build(void)
{
	volatile u8 *slot = (volatile u8 *)0x18D0C, *pairs = (volatile u8 *)0x18FE4;
	volatile u16 *leg = (volatile u16 *)0x18D90, *ht = (volatile u16 *)0x18DAC;
	volatile u32 *mask = (volatile u32 *)0x19834;
	u32 i, n = 0;

	for (i = 0; i < 14; i++) {
		u32 c = leg_code(i);

		slot[i] = c == 44 || c == 144 ? 0xFF : n++;
		leg[i] = c;
		pairs[2 * i] = c;
		pairs[2 * i + 1] = i;
	}
	pairs[28] = 0xFF;
	pairs[29] = 0xFF;
	for (i = 0; i < 16; i++) {
		ht[2 * i] = ndbps(0, i & 7, (i >> 3) + 1) >> 1;		/* Ndbps x 250 kb/s / 500 */
		ht[2 * i + 1] = ndbps(1, i & 7, (i >> 3) + 1) >> 1;
	}
	for (i = 0; i < 8; i++) {
		((volatile u8 *)0x1982C)[i] = (i + 4) & 7;
		mask[i] = i ? 0x14u << (i - 1) : 0;
	}
}

void rate_tables_build(void)
{
	u32 m, i;

	for (m = 0; m < 24; m++) {
		u32 bits2 = (HT_BITS2 >> (4 * (m & 7))) & 0xF, nss = (m >> 3) + 1;
		u32 n20 = 26 * bits2 * nss, n40 = 54 * bits2 * nss;	/* Ndbps: Nsd / 2 x bits2 */
		volatile u32 *r = HT_KBPS + 4 * m;

		r[0] = n20 * 250;
		r[1] = div9(n20 * 2500);
		r[2] = n40 * 250;
		r[3] = div9(n40 * 2500);
	}
	for (i = 0; i < 14; i++)
		LEG_KBPS[i] = 500 * leg_code(i);
	mac_rate_rows_build();			/* data1d-d */
	resp_tables_build();			/* data1d-e */
	rate_sets_build();			/* data1d-g */
}
