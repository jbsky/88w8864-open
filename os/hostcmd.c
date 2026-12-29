/* hostcmd.c - 88W8864 host command dispatcher (stock 0x1062), open-source,
 * command by command.
 *
 * The host writes a command (u16 code, u16 length, u16 seq, u16 result,
 * body) in its memory and its address in 0x80000C10; the firmware copies it
 * into SQRAM 0xC000200C (hc_fetch), handles it, copies the reply back
 * (hc_reply_*: code | 0x8000, result) and raises 0x80000C2C = 4.
 * Every command of the stock dispatcher is handled here; an unknown code gets
 * result 2.
 *   hc_fetch        stock 0x12458     hc_reply_len  0xBC8
 *   hc_reply_hdr    0xBE8             hc_reply_err  0xC08
 */
#include "os.h"

/* BA stream table entry (stock wrappers 0xB736/0xB746 inlined) */
#define BA_TBL(k)	(STA_RATES + (u32)(k) * 0x254)

#define BUF	0xC000200Cu
#define B16(o)	(*(volatile u16 *)(BUF + (o)))

typedef u32 (*fn0)(void);
typedef void (*fn1)(u32);
typedef u32 (*fn1r)(u32);

u8 *hc_fetch(void)
{
	u32 h = REG32(0x80000C10), len;

	if (h >= 0xFFFF) {
		dma_copy(2, BUF, h, 8, 1);
		len = REG32(BUF) >> 16;
		if (len > 0x514) {
			dma_copy(2, BUF, h, 8, 1);
			B16(6) = 1;
			B16(2) = 8;
		} else {
			dma_copy(2, BUF, h, len, 1);
		}
	}
	return (u8 *)BUF;
}

static void reply(u32 host, u8 *b, u32 len, u32 res)
{
	*(volatile u16 *)b |= 0x8000;
	*(volatile u16 *)(b + 6) = res;
	dma_copy(2, host, (u32)b, len, 2);
}

void hc_reply_len(u32 host, u8 *b)
{
	*(volatile u16 *)b |= 0x8000;
	*(volatile u16 *)(b + 6) = 0;
	dma_copy(2, host, (u32)b, *(u16 *)(b + 2), 2);
}

void hc_reply_hdr(u32 host, u8 *b)
{
	reply(host, b, 8, 0);
}

void hc_reply_err(u32 host, u8 *b)
{
	reply(host, b, 8, 1);
}

/* 0x001C: radio preamble (action 1: mode 1 long, 3 short, 5 auto) */
static __attribute__((noinline)) void hc_preamble(u8 *b)
{
	if (*(u16 *)(b + 8) == 1) {
		switch (*(u16 *)(b + 0xA)) {
		case 1:
			REG32(PREAMBLE_AUTO) = 0;
			REG8(PREAMBLE_SHORT) = 0;
			break;
		case 3:
			REG32(PREAMBLE_AUTO) = 0;
			REG8(PREAMBLE_SHORT) = 1;
			break;
		case 5:
			REG32(PREAMBLE_AUTO) = 1;
			REG8(PREAMBLE_SHORT) = 0;
			break;
		}
		mac_pre_timing(RADIO_STATE);
	}
}

/* 0x001A / 0x001B: baseband regfile / CAU register access (action 0 read) */
static __attribute__((noinline)) void hc_reg_access(u32 host, u8 *b, int cau)
{
	u32 r = *(u16 *)(b + 0xA);

	if (REG32(0x18B1C))
		hc_reply_err(host, b);
	if (*(u16 *)(b + 8)) {
		if (cau)
			cau_write(r, b[0xC]);
		else
			rf_wr(r, b[0xC]);
	} else {
		b[0xC] = cau ? cau_read(r) : rf_rd(r);
	}
	hc_reply_len(host, b);
}

/* 0x0020: antenna configuration */
static __attribute__((noinline)) void hc_antenna(u8 *b)
{
	u32 v = *(u16 *)(b + 0xA), c;

	switch (*(u16 *)(b + 8)) {
	case 1:
		if (v == 0xFFFF)
			break;
		REG8(0x1901C) = 0;
		c = ST32(RADIO_STATE, 0x50);
		REG8(0x1901D) = c == 2 ? 0 : c;
		ST32(RADIO_STATE, 0x50) = v == 4 ? 15 : v == 3 ? 7 : v == 2 ? 3 : 1;
		chan_switch();
		break;
	case 2:
		rt_ant_mask(v);
		break;
	case 3:
		REG32(0x1920C) = v & 0xFF;
		REG32(0x19208) = v >> 8;
		break;
	case 4:
	case 8:
		c = REG8(*(u16 *)(b + 8) == 4 ? 0x1901D : 0x1901C);
		*(u16 *)(b + 0xA) = c >= 2 ? 0xFFFF : c + 1;
		break;
	}
}

typedef u32 (*fn2)(u32, u32);

/* 0x0050: per-BSS enable bit (st+0x1B6), applied to MAC+0x300 bit 2 */
static __attribute__((noinline)) void hc_bss_bit(u8 *b)
{
	u32 m = 1u << b[5], v = ST16(RADIO_STATE, 0x1B6);

	v = *(u32 *)(b + 8) ? v | m : v & ~m;
	ST16(RADIO_STATE, 0x1B6) = v;
	mac_300_b2(v & 0xFFFF);
}

/* 0x0123: flag 0x18B64; clearing it also runs stock 0x10296 */
static __attribute__((noinline)) void hc_123(u8 *b)
{
	if (*(u16 *)(b + 8)) {
		REG8(WMM_ON) = 1;
	} else {
		REG8(WMM_ON) = 0;
		mac_cw_init();
	}
}

/* 0x1122: station entry update (0: field 0x8E, 1/3: add, 2: remove) */
static __attribute__((noinline)) void hc_sta(u8 *b)
{
	u32 a = *(u32 *)(b + 8) & 0xFF, p = (u32)b + 0x10, r;

	irq_save();
	if (a == 0) {
		r = sta_find_ctx((const volatile u8 *)p);
		if (r)
			REG8(r + 0x8E) = b[0x16];
	} else if (a == 1) {
		key_set((u8 *)p, 0);
	} else if (a == 3) {
		r = sta_find_ctx((const volatile u8 *)(p + 0x3A));
		key_set((u8 *)p, (u8 *)r);
	} else if (a == 2) {
		key_del((u8 *)p);
	}
	irq_restore();
}

/* 0x0003: hardware spec - MAC address (0xFF: read back, else set) and
 * capabilities, firmware version 0x0702091B (stock) - a feature step that
 * changes the host contract reports 0x0702F0xx (the driver's MWL_OPEN_FW_RELEASE) */
static void mac_addr_regs(void);

static __attribute__((noinline)) void hc_hw_spec(u8 *b)
{
	u8 *mac = (u8 *)OWN_MAC;

	if (b[0xE] == 0xFF) {
		os_memcpy(b + 0xE, mac, 6);
	} else {
		os_memcpy(mac, b + 0xE, 6);
		mac_addr_regs();
	}
	*(u16 *)(b + 0x16) = 3;
	*(u16 *)(b + 0xC) = 1;
	hif_ring_init((u32 *)(b + 0x1C));
	b[8] = 7;
	b[9] = 2;		/* stock 0x124D8 */
	*(u16 *)(b + 0x14) = ST32(RADIO_STATE, 0xF4);
	*(u32 *)(b + 0x18) = OS_FW_RELEASE;
	b[0x28] |= 1;
}

/* 0x0019: 32-bit access to 0x80000000 | addr (action 0 read) */
static __attribute__((noinline)) void hc_mem_access(u32 host, u8 *b)
{
	volatile u32 *p = (volatile u32 *)(0x80000000u | *(u16 *)(b + 0xA));

	if (REG32(0x18B1C))
		hc_reply_err(host, b);
	if (*(u16 *)(b + 8))
		*p = *(u32 *)(b + 0xC);
	else
		*(u32 *)(b + 0xC) = *p;
}

typedef u32 (*fn3)(u32, u32, u32);

/* 0x0004: set hw spec - host queue rings and capability flags */
static __attribute__((noinline)) void hc_set_hw_spec(u8 *b)
{
	u32 n = *(u32 *)(b + 0x24), i, q;

	hif_copy(*(u32 *)(b + 0x20), n, (u32 *)(b + 0x28));
	for (i = 0; i < *(u32 *)(b + 0x24); i++) {
		q = *(u32 *)(b + 0x28 + 4 * i);
		REG32(0xC0005C30 + 4 * i) = q;
		REG32(0xC0005C80 + 4 * i) = *(u32 *)(b + 0x28 + 4 * i) + (*(u32 *)(b + 0x7C) << 6);
	}
	(void)q;
	ST32(RADIO_STATE, 0x2C) = (REG8(b + 0x78) & 8) ? 0 : 1;	/* re-read each time, as stock */
	REG8(RADIO_STATE + 0x40) = (REG8(b + 0x78) >> 4) & 1;
	REG8(RADIO_STATE + 0x41) = (REG8(b + 0x78) >> 5) & 1;
	REG8(RADIO_STATE + 0x42) = (REG8(b + 0x78) >> 6) & 1;
	REG8(RADIO_STATE + 0x43) = REG8(b + 0x78) >> 7;
	ST16(RADIO_STATE, 0x1C) = (b[0x79] >> 2) & 1;
	REG32(0x18B10) = 1;
}

/* 0x0014: station info (sub 1..3) or MAC statistics */
static __attribute__((noinline)) void hc_stats(u8 *b)
{
	static const u16 mreg[9] = { 0x840, 0x844, 0x848, 0x850, 0x854, 0x85C, 0x860,
				     0x458, 0x45C };
	static const u8 toff[9] = { 0, 0x54, 0x40, 0x58, 0x5C, 0x44, 0x4C, 0x60, 0x64 };
	u32 r, i;

	switch (b[5]) {
	case 1:
		os_memclr(b + 8, 0xC0);
		sta_macs(b + 8);
		own_mac_get(b + 0x44, 0, 0);
		for (i = 0; i < 16; i++)
			own_mac_get(b + 0x4A + 6 * i, 1, i);
		break;
	case 2:
		r = sta_find_ctx((const volatile u8 *)((u32)b + 8));
		os_memclr(b + 0xE, 0xBA);
		if (r) {
			b[0xE] = REG8(r + 0x8E);
			os_memcpy(b + 0xF, (void *)(r + 0x30), 0xB9);
		}
		break;
	case 3:
		r = sta_find_ctx((const volatile u8 *)((u32)b + 8));
		os_memclr(b + 0xE, 0xBA);
		if (r) {
			b[0xC] = REG8(r + 0x8F);
			b[0xD] = *(volatile u16 *)(r + 0xA);
			b[0xE] = REG8(r + 0xD);
			b[0xF] = REG8(STA_RATES + REG8(r + 0xD) * 0x95 * 4 + 0x242);
			b[0x10] = *(volatile u16 *)(r + 0xA);
			os_memcpy(b + 0x20, (void *)(r + 0xE), 0xA8);
		} else {
			b[0x10] = REG32(CUR_WIDTH);
			b[0x11] = ST32(RADIO_STATE, 0xEC);
			b[0x12] = REG8(RADIO_STATE + 0x41);
			b[0x13] = REG8(RADIO_STATE + 0x40);
			b[0x21] = tbl_count();
			b[0x24] = REG32(0x18C50);
		}
		break;
	default:
		for (i = 0; i < 9; i++)
			REG32(0x1EA0C + toff[i]) += REG32(MAC_REGS + mreg[i]);
		os_memcpy(b + 8, (void *)MAC_COUNTERS, 0x84);
		break;
	}
}

typedef void (*fn4)(u32, u32, u32, u32);
typedef void (*fn5)(u32, u32, u32, u32, u32);
typedef u32 (*fn4r)(u32, u32, u32, u32);

/* 0x001D: memory access (type 0: read up to 64 words, 1: write a word,
 * 2: read 256 bytes) */
static __attribute__((noinline)) void hc_mem(u32 host, u8 *b)
{
	u32 a = *(u32 *)(b + 8), i;

	if (REG32(0x18B1C))
		hc_reply_err(host, b);
	switch (*(u16 *)(b + 0xE)) {
	case 0:
		if (*(u16 *)(b + 0xC) > 0x40)
			break;
		for (i = 0; *(u16 *)(b + 0xC) > i; i = (i + 1) & 0xFF) {
			*(u32 *)(b + 0x10 + 4 * i) = *(volatile u32 *)a;
			a += 4;
		}
		break;
	case 1:
		*(volatile u32 *)a = *(u32 *)(b + 0x10);
		break;
	case 2:
		os_memcpy(b + 0x10, (void *)a, 0x100);
		break;
	}
}

/* 0x001F: tx power (action 1 set table, 2 DPD table, 3 query) */
static __attribute__((noinline)) int hc_txpower(u32 host, u8 *b)
{
	u32 band = *(u16 *)(b + 0xA), ch = *(u16 *)(b + 0xC), m = *(u16 *)(b + 0xE);
	u32 bw = 0, on = 1, sel = 0x18AFC, a = *(u16 *)(b + 8);

	if (band == 4 && (m == 0 || m == 5)) {
		bw = 4;
		sel = 1;
	} else {
		if (m == 0 || m == 4) {
			bw = 1;
			if (*(u16 *)(b + 0x10) != 1)
				on = 0;
		} else if (m == 2) {
			bw = 0;
		} else if (m == 1) {
			bw = 2;
		}
		if (band == 4)
			sel = 1;
		else if (band == 1)
			sel = 0;
	}
	if (REG8(0x18A91)) {
		if (a != 3) {
			hc_reply_err(host, b);
			return 0;
		}
		pwr_tbl_for((volatile u16 *)((u32)b + 0x12), REG32(CUR_BAND), REG32(CUR_CHANNEL), REG32(CUR_WIDTH), on);
		return 1;
	}
	if (a == 3) {
		pwr_tbl_for((volatile u16 *)((u32)b + 0x12), sel, ch, bw, on);
		return 1;
	}
	if (a == 1) {
		tbl16_load((u16 *)(b + 0x12));
		pwr_tbl_get(sel, ch, bw, on);
	} else if (a == 2) {
		rf_dpd_load((void *)(b + 0x12));
	}
	chan_switch();
	rate_state_init((void *)RADIO_STATE);
	return 1;
}

/* 0x010A: set RF channel - band / width / channel into st, retune; the
 * 5 GHz channel can be checked against a board list (cal block id 0x10) */
static __attribute__((noinline)) int hc_set_channel(u32 host, u8 *b)
{
	static const u8 ok5[9] = { 0x24, 0x28, 0x2C, 0x30, 0x95, 0x99, 0x9D, 0xA1, 0xA5 };
	u32 f = b[0xB] & 0x3F, w, i;

	if ((f & 4) && REG8(0x18A91) && ST32(RADIO_STATE, 0xF4) == 16) {
		for (i = 0; i < 9 && b[0xA] != ok5[i]; i++)
			;
		if (i == 9) {
			hc_reply_err(host, b);
			return 0;
		}
	}
	REG32(0x18D70) = 40;
	REG32(0x18D74) = 50;
	REG32(0x18D78) = 20;
	REG32(0x18D7C) = 8;
	REG32(0x18D80) = 4;
	if (*(u16 *)(b + 8) != 1)
		return 1;
	if (f & 1) {
		REG32(CUR_BAND) = 0;
		REG32(0x18D78) = 0x91;
		REG32(0x18D7C) = 0x61;
		REG32(0x18D80) = 0x20;
		REG32(0x18D70) = 0x26;
		REG32(0x18D74) = 0x46;
	} else if (f & 4) {
		REG32(CUR_BAND) = 1;
	}
	ST32(RADIO_STATE, 0xF0) = (b[0xC] >> 3) & 7;
	ST32(RADIO_STATE, 0xEC) = (b[0xC] >> 3) & 1 ? 0 : 1;
	w = ((b[0xB] | (u32)b[0xC] << 8) >> 6) & 0x1F;
	if (w == 1) {
		REG32(CUR_WIDTH) = 2;
		ST32(RADIO_STATE, 0xEC) = 0;
	} else if (w == 2) {
		REG32(CUR_WIDTH) = 0;
		ST32(RADIO_STATE, 0xEC) = 0;
		ST32(RADIO_STATE, 0xF0) = 0;
	} else if (w == 5) {
		REG32(CUR_WIDTH) = 4;
	} else {
		REG32(CUR_WIDTH) = 1;
	}
	REG32(CUR_CHANNEL) = b[0xA];
	chan_switch();
	rate_state_init((void *)RADIO_STATE);
	ant_update(0, rt_ant(), REG32(CUR_WIDTH));
	rt_legacy_bw();
	REG8(0x18AFD) = 1;
	dpd_tbl_init();
	if (REG8(0x18A91))
		rf_dpd_tbl((void *)RADIO_STATE);
	return 1;
}

/* 0x010F: per-queue setting over the MAC+0x380 queues, flag 0x18B74 */
static __attribute__((noinline)) void hc_10f(u8 *b)
{
	u32 n, i;

	if (REG32(SOFTAP_MODE)) {
		n = mac_380_count();
		for (i = 0; i < n; i++)
			bss_cap(i & 0xFF, *(u32 *)(b + 8), 1);
	}
	REG32(ERP_PROTECTION) = (*(u32 *)(b + 8) & 2) ? 1 : 0;
	bss_mgmt_rate(b[5]);
}

/* 0x0115: EDCA parameters of queue b[0x15] */
static __attribute__((noinline)) void hc_edca(u8 *b)
{
	u32 q = b[0x15];

	mac_a0_set(q, *(u32 *)(b + 0x10));
	ST32(RADIO_STATE, 0x58 + 16 * b[0x15]) = *(u32 *)(b + 0x10);
	mac_a4_set(b[0x15], *(u32 *)(b + 0xC));
	ST32(RADIO_STATE, 0x5C + 16 * b[0x15]) = *(u32 *)(b + 0xC);
	if (*(u16 *)(b + 8) & 2) {
		mac_260_set(b[0x15], *(u16 *)(b + 0xA));
		ST32(RADIO_STATE, 0x64 + 16 * b[0x15]) = *(u16 *)(b + 0xA);
	}
	if (*(u16 *)(b + 8) & 4) {
		tbtt_slot(b[0x15], b[0x14]);
		ST32(RADIO_STATE, 0x60 + 16 * b[0x15]) = b[0x14];
	}
}

/* 0x0120: radio on/off modes (st+0xFC) */
static __attribute__((noinline)) void hc_120(u8 *b)
{
	switch (*(u16 *)(b + 8)) {
	case 2:
		MAC(0x820) |= 0x10000;
		mac_644_set(1);
		MAC(0x2D4) &= ~0x30u;
		MAC(0x824) &= ~4u;
		mac_radio_en(1);
		/* fall through */
	case 0:
		ST32(RADIO_STATE, 0xFC) = 0;
		dfs_stop();
		chan_switch();
		break;
	case 1:
		ST32(RADIO_STATE, 0xFC) = 1;
		chan_switch();
		MAC(0x820) &= ~0x10000u;
		MAC(0x824) |= 4;
		mac_644_set(0);
		MAC(0x2D4) |= 0x30;
		mac_radio_en(0);
		dfs_start(ST32(RADIO_STATE, 0xF4), *(u16 *)(b + 0xA), RADIO_STATE);
		break;
	case 3:
		dfs_start(ST32(RADIO_STATE, 0xF4), *(u16 *)(b + 0xA), RADIO_STATE);
		ST32(RADIO_STATE, 0xFC) = 1;
		chan_switch();
		break;
	}
}

/* 0x0124 / 0x0141: get (0) / set (1) of st+0x38 / st+0x30 */
static __attribute__((noinline)) void hc_getset(u8 *b, u32 off)
{
	if (*(u32 *)(b + 8) == 1)
		ST32(RADIO_STATE, off) = *(u32 *)(b + 0xC);
	else if (*(u32 *)(b + 8) == 0)
		*(u32 *)(b + 0xC) = ST32(RADIO_STATE, off);
}

/* 0x0127: per-BSS rate tables */
static __attribute__((noinline)) void hc_127(u8 *b)
{
	u8 *t = (u8 *)(HOST_IES + b[5] * 0x15F);

	if (*(u16 *)(b + 8) != 1)
		return;
	t[0] = *(u16 *)(b + 0xA);
	os_memcpy(t + 3, b + 0x10, t[0]);
	t = (u8 *)(HOST_IES + b[5] * 0x15F);
	t[1] = *(u16 *)(b + 0xC);
	os_memcpy(t + 0x97, b + 0xA4, t[1]);
	t[2] = *(u16 *)(b + 0xE);
	os_memcpy(t + 0xAF, b + 0xBC, t[2]);
}

/* 0x0128: one tx power value for every rate */
static __attribute__((noinline)) void hc_128(u8 *b)
{
	u16 t[16];
	u32 i;

	for (i = 0; i < 16; i++)
		t[i] = *(u16 *)(b + 8);
	tbl16_load((u16 *)t);
	pwr_tbl_get(REG32(CUR_BAND), REG32(CUR_CHANNEL), REG32(CUR_WIDTH), ST32(RADIO_STATE, 0xEC));
	chan_switch();
}

/* 0x0140: st+0x34 (bit 15 of every station rate entry) */
static __attribute__((noinline)) void hc_140(u8 *b)
{
	u32 p, e, base, i, w;

	if (*(u32 *)(b + 8) == 0) {
		*(u32 *)(b + 0xC) = ST32(RADIO_STATE, 0x34);
		return;
	}
	if (*(u32 *)(b + 8) != 1)
		return;
	if (ST32(RADIO_STATE, 0x34) == *(u32 *)(b + 0xC))
		return;
	ST32(RADIO_STATE, 0x34) = *(u32 *)(b + 0xC);
	if (!REG32(FIXED_RATE_ON)) {
		irq_save();
		mq_reset();
		while (mq_pop(&p) == 1) {
			if (!*(volatile u16 *)(p + 0xA))
				continue;
			e = STA_RATES + REG8(p + 0xD) * 0x95 * 4;
			base = 0xC00B57AC + REG32(e) * 160;
			for (i = 0; i < 3; i++) {
				w = REG32(base + 8 * i);
				REG32(base + 8 * i) = (w & ~0x8000u) | (ST32(RADIO_STATE, 0x34) & 1) << 15;
				w = REG32(base + 8 * i + 0x20);
				REG32(base + 8 * i + 0x20) = (w & ~0x8000u) | (ST32(RADIO_STATE, 0x34) & 1) << 15;
			}
			for (i = 0; REG32(e + 0x58) >= i; i = (i + 1) & 0xFF) {
				w = REG32(e + 8 * i + 0x68);
				if (w & 3)
					REG32(e + 8 * i + 0x68) = (w & ~0x8000u) | (ST32(RADIO_STATE, 0x34) & 1) << 15;
			}
		}
		irq_restore();
	}
	rt_flags();
}

/* 0x1103: 6-byte entry at 0xC000310C, reply of 14 bytes */
static __attribute__((noinline)) void hc_1103(u32 host, u8 *b)
{
	os_memcpy((void *)0xC000310C, b + 8, 6);
	B16(0) |= 0x8000;
	B16(6) = 0;
	if (REG32(SOFTAP_MODE) && !*(volatile u16 *)0xC000310C)
		REG8(BSS_STA_COUNT + b[5]) += 1;
	tim_update_if(b[5], *(volatile u16 *)0xC000310C,
		      *(volatile u16 *)0xC000310E | (u32)*(volatile u16 *)0xC0003110 << 16);
	dma_copy(2, host, (u32)b, 14, 2);
}

static void mac_addr_regs(void)
{
	u32 w = REG16(OWN_MAC) | (u32)ST16(RADIO_STATE, 0x20) << 16;

	MAC(0x528) = w;
	MAC(0x52C) = ST16(RADIO_STATE, 0x22) | (w & 0xFFFF0000);
}

/* 0x0202: MAC address / BSS entry */
static __attribute__((noinline)) void hc_202(u8 *b)
{
	switch (*(u16 *)(b + 8)) {
	case 0:
		os_memcpy((void *)OWN_MAC, b + 0xA, 6);
		mac_addr_regs();
		break;
	case 1:
		os_memcpy((void *)0x1874E, b + 0xA, 6);
		REG32(0x18740) = 1;
		if (!REG32(0x18D54))
			REG32(0x18D54) = 1;
		bss_hw_start(RADIO_STATE, REG8(BSS_SLOTS + b[5]), 1, b + 0xA);
		break;
	case 2:
		mac_addr_set(b + 0xA);
		mac2_set(b + 0xA);
		break;
	case 3:
		bss_hw_start(RADIO_STATE, 0, 0, b + 0xA);
		break;
	}
}

#define BSS(i)	(BSS_TABLE + (i) * 0x13F)

/* 0x1100: BSS start (bit 0) / update (bit 7) / stop, reply of 12 bytes */
static __attribute__((noinline)) void hc_1100(u32 host, u8 *b)
{
	u32 a = *(u32 *)(b + 8), i = b[5], x4, x5, x0, w, m;

	B16(0) |= 0x8000;
	B16(6) = 0;
	if (a & 1) {
		mac_46c_set(REG32(SOFTAP_MODE));
		if (b[5] < 16)
			bss_start(b[5], (u8 *)BSS(b[5]));
		else
			bss_enable(REG8(BSS_SLOTS + b[5]));
		MAC(0x300) |= 8;
	} else if (a & 0x80) {
		if (b[5] < 16) {
			bss_cap(b[5], 0, 0);
			i = b[5];
		} else {
			i = REG8(BSS_SLOTS + b[5]);
		}
		bss_disable(i);
	} else {
		REG32(ERP_PROTECTION) = 0;
		bss_mgmt_rate(b[5]);
		if (b[5] < 16)
			bss_cap(b[5], 0, 0);
		MAC(0x824) |= 4;
		MAC(0x300) &= ~8u;
		mac_644_set(0);
		rf_reset3();
	}
	dma_copy(2, host, (u32)b, 12, 2);
	cam_init();
	m = ST32(RADIO_STATE, 0x15C);
	if (m == 1 || m == 5) {
		REG8(0x1C46A) = 0;
		REG8(0x1C46B) = 0;
		REG8(0x1C474) = 0;
	} else {
		REG8(0x1C468) = 0;
		REG8(0x1C469) = 3;
		REG8(0x1C46B) = 0;
		REG8(0x1C46C) = 0;
		REG8(0x1C46F) = 5;
		REG8(0x1C471) = 0;
		REG8(0x1C472) = 1;
		REG8(0x1C46D) = 1;
		REG8(0x1C46A) = 1;
		REG8(0x1C46E) = 0;
		REG8(0x1C470) = 0;
	}
	rf_wr(0x4DF, 0xFF);
	x4 = rt_ht_cls(0, 0) & 0xFF;
	x5 = rt_ht_cls(0, 1) & 0xFF;
	x0 = rt_vht_cls(0, 4, 0) & 0xFF;
	m = MAC(0x88);
	w = x0 << 24 | x0 << 16 | x5 << 8 | x4;
	REG32(0x8000B010) = w;
	REG32(0x8000B014) = w;
	MAC(0x88) = m | 0x0F000000;
}

/* 0x1101: BSS entry b[5] (0x13F bytes), reply of 0x147 bytes */
static __attribute__((noinline)) void hc_1101(u32 host, u8 *b)
{
	os_memcpy((void *)BSS(b[5]), b + 8, 0x13F);
	B16(0) |= 0x8000;
	B16(6) = 0;
	dma_copy(2, host, (u32)b, 0x147, 2);
	REG32(BCN_PENDING + 4 * b[5]) = BSS(b[5]);
	if (os_memcmp((const volatile u8 *)OWN_MAC, (const volatile u8 *)BSS(b[5]), 6)) {
		os_memcpy((void *)OWN_MAC, (void *)BSS(b[5]), 6);
		mac_addr_regs();
	}
}

typedef u32 (*fn7)(u32, u32, u32, u32, u32, u32, u32);

static void put32u(u8 *p, u32 v)	/* unaligned word store, as stock (str.w at an odd address) */
{
	__asm__ volatile("str %0, [%1]" : : "r"(v), "r"(p) : "memory");
}

static u32 get32u(const u8 *p)
{
	u32 v;

	__asm__ volatile("ldr %0, [%1]" : "=r"(v) : "r"(p) : "memory");
	return v;
}

/* 0x1111: new station (type 0 add, 1 update, 2 remove) */
static __attribute__((noinline)) void hc_1111(u32 host, u8 *b)
{
	u32 fail = 0, t = *(u16 *)(b + 0x12), p;

	if (t == 0) {
		if (sta_add(b[5], b + 0xA, *(u16 *)(b + 8), *(u16 *)(b + 0x10),
			    (u32)b + 0x16, b + 0x37, b[0x38]) != 1)
			fail = 1;
		ba_tbl_clear();
	} else if (t == 1) {
		if (!sta_set_ids(b + 0xA, *(u16 *)(b + 8), *(u16 *)(b + 0x10)))
			fail = 1;
		ba_tbl_clear();
	} else if (t == 2) {
		if (sta_remove(b + 0xA) == 6)
			fail = 1;
	}
	p = sta_find_ctx((const volatile u8 *)((u32)b + 0xA));
	put32u(b + 0x39, p);
	if (fail) {
		hc_reply_err(host, b);
		return;
	}
	hc_reply_len(host, b);
	if (*(u16 *)(b + 0x12) || !*(u16 *)(b + 8))
		return;
	if (*(volatile u16 *)0x18B04 == 1) {
		REG32(0x18B30) = REG8(get32u(b + 0x39) + 0xD);
		*(volatile u16 *)0x18B06 = 1;
	}
}


/* 0x11F0 (open firmware): new rate block of a known station - b+8 MAC,
 * b+0xE the 33-byte peer block of SET_NEW_STN (legacy, HT MCS, caps, VHT
 * map), already ANDed by the host with its rate mask.  Replaces the block
 * and rebuilds the station's ladder in place (rate_set_build +
 * rate_sta_reset, as rt_ant_set does): keys, block-ack state and the
 * station entry are left alone.  The management slots (+572..576, +579,
 * +584) are reset first, as sta_init does, so none points past the new set. */
static __attribute__((noinline)) void hc_11f0(u32 host, u8 *b)
{
	u32 p = sta_find_ctx((const volatile u8 *)((u32)b + 8)), s, S, i;

	if (!p) {
		hc_reply_err(host, b);
		return;
	}
	s = STA_RATES + 596 * REG8(p + 13);
	S = STA_TABLE + 276 * (REG32(s) & 0xFF);
	sta_vht_left(b + 0xE);
	/* feature ra4: the peer's CAM entry (PHY mode: legacy, HT one or two
	 * streams) is derived from the rates at station add (sta_rates, stock
	 * 0x8368): derive it again from the new block, else a peer added under
	 * a mask without HT keeps a legacy entry once the mask is cleared and
	 * runs at ~60 % of its HT throughput */
	sta_rates(b + 0xE, b + 8, REG8(p + 13), b[5], (u32)(b + 8));
	irq_save();
	os_memcpy((void *)(S + 30), b + 0xE, 33);
	for (i = 0; i < 5; i++)
		REG8(s + 572 + i) = 0xFF;
	REG8(s + 579) = 0xFF;
	REG32(s + 584) = 0xFF;
	sta_rate_init((volatile u8 *)s, (REG8(S + 40) & 12) ? 1 : 0);
	irq_restore();
	hc_reply_len(host, b);
}

/* 0x1128 / 0x1129 / 0x1130: per active queue (MAC+0x380) settings */
static __attribute__((noinline)) void hc_1128(u8 *b)
{
	u32 n = mac_380_count(), i;

	for (i = 0; i < n; i++) {
		if (*(u32 *)(b + 8))
			bss_bcn_on(i & 0xFF);
		else
			bss_bcn_off(i & 0xFF);
	}
}

static __attribute__((noinline)) void hc_1129(u8 *b)
{
	u32 n = mac_380_count(), i;
	u8 t[4];

	t[2] = *(u32 *)(b + 8);
	for (i = 0; i < n; i++)
		bss_csa_set(i & 0xFF, (const volatile u8 *)((u32)t));
}

static __attribute__((noinline)) void hc_1130(u8 *b)
{
	u32 n = mac_380_count(), i;
	u8 t[0x100];

	if (!*(u32 *)(b + 8)) {
		for (i = 0; i < n; i++)
			bcn_ie_clr_a(i & 0xFF);
		return;
	}
	t[0] = 7;
	t[2] = b[0xC];
	t[3] = b[0xD];
	t[4] = b[0xE];
	if (b[0x13]) {
		t[1] = b[0x13] + 3;
		os_memcpy(t + 5, b + 0x14, b[0x13]);
	} else {
		t[1] = b[0xF] + 3;
		os_memcpy(t + 5, b + 0x10, b[0xF]);
	}
	for (i = 0; i < n; i++)
		bcn_ie_set_a(i & 0xFF, (const void *)((u32)t));
}

/* 0x1134: copy of a firmware table (0x21..0x24) */
static __attribute__((noinline)) void hc_1134(u8 *b)
{
	u32 v = b[8];

	b[0xC] = v;
	switch (v) {
	case 0x21:
		b[0xE] = 0x44;
		b[0xF] = 0;
		os_memcpy(b + 0x18, (void *)0x19044, 0x38);
		break;
	case 0x22:
		b[0xE] = 0x30;
		b[0xF] = 0;
		os_memcpy(b + 0x18, (void *)0x1907C, 0x24);
		break;
	case 0x23:
		b[0xE] = 0xA0;
		b[0xF] = 0;
		os_memcpy(b + 0x20, (void *)0x190A0, 0x8C);
		break;
	case 0x24:
		b[0xE] = 0x40;
		b[0xF] = 0;
		os_memcpy(b + 0x20, (void *)0x1912C, 0x2C);
		break;
	}
}

/* 0x1135: station power-save mode bits */
static __attribute__((noinline)) void hc_1135(u8 *b)
{
	u32 sel = 1, p = sta_find_ctx((const volatile u8 *)((u32)b + 8));

	if (!p)
		return;
	if (b[0xE]) {
		REG8(p + 0x18) = (REG8(p + 0x18) & ~0xCu) | (b[0xF] & 3) << 2;
		if (!b[0xF])
			sel = 0;
	} else {
		REG8(p + 0x18) |= 0xC;
	}
	REG32(0x18D50) = ((REG8(p + 0x18) >> 2) & 3) == 1 ? 1 : 0;
	bss_mgmt_rate(b[5]);
	sta_slot_init(REG8(p + 0xD), sel);
}

static void put16u(u8 *p, u32 v)	/* unaligned halfword store, as stock */
{
	__asm__ volatile("strh %0, [%1]" : : "r"(v), "r"(p) : "memory");
}

/* 0x1151: power-save / beacon config table 0x1C468 */
static __attribute__((noinline)) void hc_1151(u8 *b)
{
	u32 v = b[8];

	if (v == 3) {
		REG32(0x1873C) = 1;
	} else if (v == 4) {
		REG32(0x1873C) = 2;
	} else if (v == 5) {
		REG32(0x1873C) = 3;
	} else if (v == 6) {
		REG32(0x1873C) = 0;
	} else {
		REG8(0x1C468) = v;
		REG8(0x1C469) = b[9];
		REG8(0x1C46B) = b[0xA];
		REG8(0x1C46C) = b[0xB];
		REG8(0x1C46F) = b[0xC];
		REG8(0x1C471) = b[0xD];
		REG8(0x1C472) = b[0xE];
		REG8(0x1C46D) = 1;
		REG8(0x1C46A) = 1;
		REG8(0x1C46E) = 0;
		REG8(0x1C470) = 0;
		if (REG8(0x1C46B))
			MAC(0xD94) |= 8;
	}
}

static __attribute__((noinline)) void hc_1154(u8 *b)
{
	u32 v = b[8];

	if (v == 4) {
		REG8(0x18B02) = b[9];
		return;
	}
	REG8(0x1C474) = v;
	if (!(v & 0xFF))
		return;
	REG8(0x1C475) = b[9];
	REG32(0x1C478) = 0;
	REG32(0x1C480) = b[9];
	REG8(0x1C47C) = 0;
	REG8(0x1C484) = 0;
}

/* 0x1160: firmware tables to the host (b[5] low nibble selects) */
static __attribute__((noinline)) void hc_1160(u8 *b)
{
	u32 idx = b[5] >> 4;

	switch (b[5] & 0xF) {
	case 5:
		*(u32 *)(b + 8) = REG32(MAC_CTX + 0x1CC);
		os_memcpy(b + 0xC, (void *)(MAC_CTX + idx * 1288 + 0x1D0), 0x508);
		*(volatile u16 *)(b + 2) = 0x514;
		break;
	case 1:
		os_memcpy(b + 8, (void *)MAC_CTX, 0x18C);
		*(volatile u16 *)(b + 2) = 0x194;
		break;
	case 4:
		os_memcpy(b + 8, (void *)0x1ECB8, 0x40);
		*(volatile u16 *)(b + 2) = 0x48;
		break;
	case 6:
		os_memcpy(b + 0xC, (void *)0x1F208, 0x508);
		*(volatile u16 *)(b + 2) = 0x514;
		break;
	case 10:
		*(u32 *)(b + 8) = RX_COUNTERS;
		*(volatile u16 *)(b + 2) = 12;
		break;
	}
}

/* 0x1158: radio bring-up measurement on a copy of the state, then 0x1160 */
static __attribute__((noinline)) void hc_1158(u8 *b)
{
	u32 cp[0x1D8 / 4], t[8], i, j;

	os_memcpy(cp, (void *)RADIO_STATE, 0x1D8);
	if (!REG32(0x18778)) {
		rf_orch(cp);
		chan_switch();
	}
	for (i = 0; i < 8; i++)		/* stock 0xCBD2 (freed): 8 words from 0x1C4A8 */
		t[i] = REG32(0x1C4A8 + 4 * i);
	for (i = 0; i < 4; i++)
		for (j = 0; j < 2; j++)
			*(u32 *)(b + 8 * i + 4 * j + 8) = t[2 * i + j];
	hc_1160(b);
}

/* 0x1168: station MCS map (2 bits per stream, 3 = none) */
static __attribute__((noinline)) void hc_1168(u8 *b)
{
	u32 p = sta_find_ctx((const volatile u8 *)((u32)b + 8)), e, w, n = 1, k, sh;

	if (!p)
		return;
	e = STA_TABLE + REG8(p + 0xD) * 276 + 30;
	REG8(e + 32) = b[0xE];
	w = get32u((u8 *)(e + 24));
	for (k = 8; k >= 2; k--)
		if (((w >> (2 * (k - 1))) & 3) != 3) {
			n = k;
			break;
		}
	if (b[0xF] > n) {
		while (b[0xF] > n) {
			w = get32u((u8 *)(e + 24));
			sh = 2 * n;
			w &= (u16)~(3u << sh);
			w |= (u16)((w & 3) << sh);
			n = (n + 1) & 0xFF;
			put32u((u8 *)(e + 24), w);
		}
	} else if (b[0xF] < n) {
		while (b[0xF] < n) {
			w = get32u((u8 *)(e + 24)) | 0xC000u >> (2 * (8 - n));
			n = (n - 1) & 0xFF;
			put32u((u8 *)(e + 24), w);
		}
	}
	sta_rate_blk(b[5], (u8 *)e, REG8(p + 0xD));
}

typedef u32 (*fn5r)(u32, u32, u32, u32, u32);

/* 0x1121: per active queue setting (0x9A88) from a 5-byte descriptor */
static __attribute__((noinline)) void hc_1121(u8 *b)
{
	u32 n = mac_380_count(), i;
	u8 t[8];

	REG8(BSS_GLOBALS) = *(u32 *)(b + 0x1C);
	t[3] = *(u32 *)(b + 8);
	t[2] = *(u32 *)(b + 0xC);
	t[4] = *(u32 *)(b + 0x10);
	for (i = 0; i < n; i++)
		txq_cfg(i & 0xFF, t, (*(u16 *)(b + 0x14) >> 6) & 0x1F,
				    (b[0x15] >> 3) & 7, *(u32 *)(b + 0x18) & 0xFF);
}

#define RT(i)	REG32(RATE_WORDS + 8 * (i))
#define RT1(i)	REG32(RATE_WORDS + 8 * (i) + 4)
#define BFI(w, v, lsb, n) (((w) & ~(((1u << (n)) - 1) << (lsb))) | (((v) & ((1u << (n)) - 1)) << (lsb)))

static u32 bits_set(u32 v)
{
	u32 n = 0;

	while (v) {
		n++;
		v &= v - 1;
	}
	return n;
}

/* entry i of the fixed-rate table from rate descriptor e (b + 16 i) */
static __attribute__((noinline)) u32 rate_entry(u32 i, u8 *e, u32 last, u32 bit2)
{
	u32 w, r = *(u32 *)(e + 0x1C) & 0xFF, t = 0, v, s, m;
	u8 *t8 = (u8 *)&t;

	w = BFI(RT(i), *(u32 *)(e + 0x14), 0, 2);
	RT(i) = w;
	if ((w & 3) == 0) {
		rt_code(r, (u8 *)&t);
		RT(i) &= ~0x70u;
		v = rt_leg_cls(t8[0]);
		RT(i) = BFI(RT(i), v, 16, 6);
	} else if ((w & 3) == 2) {
		s = REG32(CUR_WIDTH);
		m = (s & 0xFF) == 4 ? 2 : s & 0xFF;
		if (last) {
			w = (w & ~3u) + 1;
			RT(i) = w;
			t = 12;
			w = m > 1 ? (w & ~0x30u) + 0x10 : BFI(w, m, 4, 2);
			RT(i) = w;
		} else {
			t = r;
			RT(i) = BFI(w, m, 4, 2) | 0x400000;
			v = rt_vht_cls(r & 0xF, s, 0);
			RT(i) = BFI(RT(i), v, 16, 6);
			if (!((t8[0] >> 4) & 3))
				RT(0) = BFI(RT(0), bit2, 2, 1);
			if (m == 0) {
				if (t8[0] == 9)
					t = 8;
				else if (t8[0] == 25)
					t = 24;
			}
		}
		w = RT(i);
		RT(i) = ST32(RADIO_STATE, 0x38) == 2 ? w | 0x40 : w & ~0x40u;
	} else {
		t = r;
		s = REG32(CUR_WIDTH);
		w = s > 1 ? (w & ~0x30u) + 0x10 : BFI(w, s, 4, 2);
		RT(i) = w;
		w = RT(i);			/* re-read, as stock */
		w = ST32(RADIO_STATE, 0x38) == 2 ? w | 0x40 : w & ~0x40u;
		RT(i) = w;
		v = rt_ht_cls(r, (w >> 4) & 3);
		RT(i) = BFI(RT(i), v, 16, 6);
	}
	return t8[0];
}

/* 0x0126: fixed / multi rate table (action 1), rate adaptation (2) */
static __attribute__((noinline)) void hc_126(u8 *b)
{
	u32 a = *(u32 *)(b + 8), bit2 = 0, i, w, v, t8;
	u8 *e;

	irq_save();
	REG32(0x18B38) = (u32)b;
	if (a == 1) {
		if (ST32(RADIO_STATE, 0x30) == 1 && bits_set(rt_ant()) > 1)
			bit2 = 1;
		if (REG32(OPT_LEVEL)) {
			mac_a0_set(2, ST32(RADIO_STATE, 0x88));
			mac_260_set(2, ST32(RADIO_STATE, 0x94));
			tbtt_slot(2, ST32(RADIO_STATE, 0x90));
		}
		rt_mgmt(b);
		if (*(u32 *)(b + 0xC) == 1) {
			REG32(FIXED_RATE_LIST) = 0;
			w = BFI(RT(0), *(u32 *)(b + 0x14), 0, 2);
			RT(0) = w;
			{
				u32 r = *(u32 *)(b + 0x1C) & 0xFF, t = 0, s, m;
				u8 *tb = (u8 *)&t;

				if ((w & 3) == 0) {
					rt_code(r, (u8 *)&t);
					RT(0) &= ~0x70u;
					v = rt_leg_cls(tb[0]);
					RT(0) = BFI(RT(0), v, 16, 6);
				} else if ((w & 3) == 2) {
					s = REG32(CUR_WIDTH);
					m = (s & 0xFF) == 4 ? 2 : s & 0xFF;
					t = r;
					RT(0) = BFI(w, m, 4, 2) | 0x400000;
					v = rt_vht_cls(r & 0xF, s, 0);
					w = BFI(RT(0), v, 16, 6);
					RT(0) = w;
					if (!((tb[0] >> 4) & 3))
						RT(0) = BFI(w, bit2, 2, 1);
				} else {
					t = r;
					s = REG32(CUR_WIDTH);
					w = s > 1 ? (w & ~0x30u) + 0x10 : BFI(w, s, 4, 2);
					RT(0) = w;
					w = ST32(RADIO_STATE, 0x38) == 2 ? w | 0x40 : w & ~0x40u;
					RT(0) = w;
					v = rt_ht_cls(r, (w >> 4) & 3);
					RT(0) = BFI(RT(0), v, 16, 6);
				}
				RT(0) = BFI(RT(0), tb[0], 8, 7);
			}
			RT1(0) |= 0xF0000;
			REG32(FIXED_RATE_TRIES) = 14;
		} else {
			REG32(FIXED_RATE_LIST) = 1;
			REG32(FIXED_RATE_TRIES) = 0;
			for (i = 0; *(u32 *)(REG32(0x18B38) + 0x10) > i; i++) {
				e = (u8 *)(REG32(0x18B38) + 16 * i);
				t8 = rate_entry(i, e, *(u32 *)(REG32(0x18B38) + 0x10) - 1 <= i, bit2);
				RT(i) = BFI(RT(i), t8, 8, 7);
				e = (u8 *)(REG32(0x18B38) + 16 * i);
				if (!*(u32 *)(e + 0x18))
					RT1(i) = BFI(RT1(i), *(u32 *)(e + 0x20), 16, 4);
				else
					RT1(i) = (RT1(i) & ~0xF0000u) + 0x20000;
				REG32(FIXED_RATE_TRIES) += (RT1(i) >> 16) & 0xF;
			}
			REG32(FIXED_RATE_TRIES) -= 1;
		}
		mac_2d4_b1(1);
		w = RT(0);
		v = rt_limit(0, (w >> 8) & 0x7F, (w >> 4) & 3, w & 3);
		for (i = 4; i <= 7; i++)
			mac_e30_set(i, v);
		rt_flags();
		REG32(FIXED_RATE_ON) = 1;
		rt_legacy_bw();
	} else if (a == 2) {
		rt_mgmt(b);
		REG32(FIXED_RATE_LIST) = *(u32 *)(REG32(0x18B38) + 0xC) == 1 ? 0 : 1;
		REG32(FIXED_RATE_ON) = 0;
	}
	irq_restore();
}

#define BA_SLOT(i)	REG32(BA_CTRL + 20 * (i) + 12)
#define BA_STA(i)	REG32(BA_STATIONS + 4 * (i))
#define BA_OFF(i)	REG8(0x18B48u + (i))
#define BA_SUB(i)	REG8(0x18B50u + (i))

static u32 rd32b(const u8 *p)
{
	return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24;
}

static u32 ba_busy(u32 r4)
{
	REG8(EVENT_STATE) = r4;
	hif_c2c_set(0x4000);
	return 0;
}

/* 0x1125 (stock 0xC28): Block-Ack stream create (0) / destroy (2) / check (4).
 * L mirrors the stock stack frame from sp+8: L[0..7] peer info (0x10262),
 * L[8..46] the 39-byte stream descriptor copied from the command. */
static __attribute__((noinline)) u32 hc_bastream(u32 macid, u8 *b)
{
	u32 Lw[12], a = *(u32 *)(b + 8), q, r4, tid, p, v, m, x, k, e;
	u8 *L = (u8 *)Lw;

	if (a == 2) {
		os_memcpy(L + 40, b + 12, 8);
		q = Lw[11];
		if (q >= 4)
			return 0;
		r4 = tid_queue(q);
		if (BA_OFF(r4))
			return 1;
		softba_close(r4);
		irq_save();
		p = BA_STA(r4);
		if (p) {
			k = BA_SUB(r4);
			if (k != 255) {
				ac_dis((volatile u8 *)(BA_TBL(k)), q);
				BA_SUB(r4) = 255;
			} else {
				ac_dis((volatile u8 *)(BA_TBL(REG8(p + 13))), q);
			}
		}
		mac_254_set_wait(r4);
		mac_e00_clr(r4);
		ba_stop(r4);
		BA_SLOT(r4) = 0;
		BA_STA(r4) = 0;
		e = 0xC0005D10u + q * 7;
		os_memclr((void *)e, 6);
		REG8(e + 6) = 0;
		BA_OFF(r4) = 1;
		irq_restore();
		return 1;
	}
	if (a != 0 && a != 4)
		return 1;
	os_memcpy(L + 8, b + 12, 39);
	if (a == 0) {
		own_mac_get(L, ST32(RADIO_STATE, 0x2C), b[5]);
		if (L[8] & 14)
			return 1;
	}
	q = L[32];
	if (q >= 4)
		return 0;
	r4 = tid_queue(q);
	if (BA_OFF(r4))
		return 0;
	if (a == 4) {
		own_mac_get(L, ST32(RADIO_STATE, 0x2C), b[5]);
		if (L[8] & 14)
			return 1;
	}
	if (BA_SLOT(r4))
		return ba_busy(r4);
	tid = L[31];
	if (!ba_free(L + 24, tid, L)) {
		REG32(0x18B28) += 1;
		return 0;
	}
	if (!ba_idle(r4)) {
		ba_stop(r4);
		BA_OFF(r4) = 1;
		return 0;
	}
	if (a == 4) {
		p = sta_find_ctx((const volatile u8 *)((u32)L + 24));
		BA_STA(r4) = p;
		if (!p)
			return 0;
		v = REG32(sq_ent_20(REG8(p + 13)));
		if (!(v & 0x7F00) || !(v & 3)) {
			REG32(0x1E940u + 4 * q) = 0;
			return 0;
		}
		x = REG32(0x1E940u + 4 * q) + 1;
		REG32(0x1E940u + 4 * q) = x;
		if ((s32)x >= 1) {
			REG32(0x1E940u + 4 * q) = 0;
			softba_check(p, L);
			return 1;
		}
		return 0;
	}
	irq_save();
	p = sta_find_ctx((const volatile u8 *)((u32)L + 24));
	BA_STA(r4) = p;
	if (!p) {
		irq_restore();
		return 0;
	}
	ba_start(r4);
	v = ba_setup(macid, L + 24, tid, Lw[5], r4, L);
	L[34] = v; L[35] = v >> 8; L[36] = v >> 16; L[37] = v >> 24;
	if (v == 255) {
		ba_busy(r4);
		irq_restore();
		return 0;
	}
	x = L[33];
	m = 1u << ((x & 3) + 13);
	if (rd32b((u8 *)p + 42)) {
		k = 1u << (((*(u16 *)(p + 44) >> 7) & 7) + 13);
		if (k > m)
			m = k;
	}
	m -= 1;
	if (REG32(FIXED_RATE_ON)) {
		k = RT(0);
		m = rt_limit(REG8(p + 13), (k >> 8) & 0x7F, (k >> 4) & 3, k & 3);
	}
	ba_qmap(r4, m, x >> 2);
	if (REG8(0x18AFC))
		ba_qen(r4);
	if (!REG32(FIXED_RATE_ON)) {
		u32 q2 = 0;

		if (L[41] | L[42] | L[43] | L[44] | L[45] | L[46])
			q2 = sta_find_ctx((const volatile u8 *)((u32)L));
		if (q2) {
			ac_en((volatile u8 *)(BA_TBL(REG8(q2 + 13))), q);
			BA_SUB(r4) = REG8(q2 + 13);
		} else {
			ac_en((volatile u8 *)(BA_TBL(REG8(p + 13))), q);
		}
	}
	if (!tid) {
		MAC(0x260 + 4 * r4) = 0;
		mac_a0_set(r4, 15);
		if (b[5] >= 16) {
			MAC(0x680 + 4 * r4) = 0x41;
			k = 0x3FF;
		} else {
			MAC(0x680 + 4 * r4) = 0x2B;
			k = 0x3F;
		}
		mac_a4_set(r4, k);
	} else {
		e = RADIO_STATE + REG8(TID_TO_AC + tid) * 16;
		mac_a0_set(r4, REG32(e + 0x58));
		mac_a4_set(r4, REG32(e + 0x5C));
		mac_260_set(r4, REG32(e + 0x64));
		tbtt_slot(r4, REG32(e + 0x60));
	}
	if (REG32(OPT_LEVEL) && !tid && !q) {
		MAC(0x270) = (sta_ht_mode(REG8(p + 13)) & 0xFF) ? 0x7FF : 0x7E;
		MAC(0x270) = 0x1FF;
	}
	ba_win(r4, L[39] | L[40] << 8);
	REG8(0x18BEAu + r4) = 1;
	mac2_set(L);
	if (tid > 5) {
		REG32(0x18BA4) = 1;
		REG32(0x18BAC) = r4;
	} else if (tid == 1 || tid == 2) {
		REG32(0x18BA4) = 0;
	}
	if (L[38])
		sta_tid_set(p, tid, 0);
	softba_open(r4, p, m, x >> 2, L);
	e = 0xC0005D10u + q * 7;
	os_memcpy((void *)e, L + 24, 6);
	REG8(e + 6) = 1;
	irq_restore();
	return 1;
}

u32 hc_dispatch(void)
{
	u8 *b = hc_fetch();
	u32 host = hif_c10_get();

	switch (*(u16 *)b & 0x7FFF) {
	case 0x1A:
		hc_reg_access(host, b, 0);
		break;
	case 0x1B:
		hc_reg_access(host, b, 1);
		break;
	case 0x20:
		hc_antenna(b);
		hc_reply_len(host, b);
		break;
	case 0x50:
		hc_bss_bit(b);
		hc_reply_hdr(host, b);
		break;
	case 0x123:
		hc_123(b);
		hc_reply_hdr(host, b);
		break;
	case 0x1122:
		hc_sta(b);
		hc_reply_hdr(host, b);
		break;
	case 0x3:
		hc_hw_spec(b);
		hc_reply_len(host, b);
		break;
	case 0x19:
		hc_mem_access(host, b);
		hc_reply_len(host, b);
		break;
	case 0x4:
		hc_set_hw_spec(b);
		hc_reply_len(host, b);
		break;
	case 0x14:
		hc_stats(b);
		hc_reply_len(host, b);
		break;
	case 0x1D:
		hc_mem(host, b);
		hc_reply_len(host, b);
		break;
	case 0x1F:
		if (hc_txpower(host, b))
			hc_reply_len(host, b);
		break;
	case 0x10A:
		if (hc_set_channel(host, b))
			hc_reply_hdr(host, b);
		break;
	case 0x10D:
		mac_addr_set(b + 0xA);
		rf_wr(0x4DF, 0xFF);
		hc_reply_hdr(host, b);
		break;
	case 0x10E:
		mac_46c_set(0);
		MAC(0x500) = 0;
		MAC(0x868) |= 3;
		MAC(0x300) |= 0x40;
		hc_reply_hdr(host, b);
		break;
	case 0x10F:
		hc_10f(b);
		hc_reply_hdr(host, b);
		break;
	case 0x113:
		if (*(u16 *)(b + 0xA))
			REG32(RTS_THRESHOLD) = *(u16 *)(b + 0xA);
		else
			REG32(RTS_ON) = 0;
		hc_reply_hdr(host, b);
		break;
	case 0x115:
		hc_edca(b);
		hc_reply_hdr(host, b);
		break;
	case 0x11D:
		if (*(u32 *)(b + 8) == 1)
			MAC(0x2D4) &= ~0x400000u;
		else if (*(u32 *)(b + 8) == 2)
			MAC(0x2D4) |= 0x400000;
		hc_reply_hdr(host, b);
		break;
	case 0x120:
		hc_120(b);
		hc_reply_hdr(host, b);
		break;
	case 0x124:
		hc_getset(b, 0x38);
		hc_reply_hdr(host, b);
		break;
	case 0x141:
		hc_getset(b, 0x30);
		hc_reply_len(host, b);
		break;
	case 0x127:
		hc_127(b);
		hc_reply_hdr(host, b);
		break;
	case 0x128:
		hc_128(b);
		hc_reply_len(host, b);
		break;
	case 0x140:
		hc_140(b);
		hc_reply_len(host, b);
		break;
	case 0x1110:
	case 0x1112:
		hc_reply_hdr(host, b);
		break;
	case 0x1103:
		hc_1103(host, b);
		break;
	case 0x201:
		REG32(RETRY_LIMIT) = 14;
		hc_reply_hdr(host, b);
		break;
	case 0x202:
		hc_202(b);
		hc_reply_hdr(host, b);
		break;
	case 0x203:
		if (*(u16 *)(b + 8) == 1)
			rt_ant_set(*(u16 *)(b + 0xA));
		hc_reply_len(host, b);
		break;
	case 0x205:
		b[8] = REG8(EVENT_STATE);
		REG8(EVENT_STATE) = 0xAA;
		hc_reply_len(host, b);
		break;
	case 0x206:
		bss_stop(b[5], b + 0xA);
		REG32(0x18740) = 0;
		hc_reply_hdr(host, b);
		break;
	case 0x1100:
		hc_1100(host, b);
		break;
	case 0x1101:
		hc_1101(host, b);
		break;
	case 0x1111:
		hc_1111(host, b);
		break;
	case 0x11F0:
		hc_11f0(host, b);
		break;
	case 0x1114:
		REG32(BSS_APMODE + 4 * b[5]) = b[8];
		hc_reply_hdr(host, b);
		break;
	case 0x1128:
		hc_1128(b);
		hc_reply_hdr(host, b);
		break;
	case 0x1129:
		hc_1129(b);
		hc_reply_hdr(host, b);
		break;
	case 0x1130:
		hc_1130(b);
		hc_reply_hdr(host, b);
		break;
	case 0x1136:
		if (*(u16 *)(b + 8) == 0)
			bcn_ie_set_b(b[5], (const void *)((u32)b + 0xA));
		else if (*(u16 *)(b + 8) == 1)
			bcn_ie_set_c(b[5], (const void *)((u32)b + 0xA));
		hc_reply_hdr(host, b);
		break;
	case 0x1139:
		if (REG8(0x18A91)) {
			hc_reply_err(host, b);
			break;
		}
		ST32(RADIO_STATE, 0xF4) = *(u16 *)(b + 8);
		hc_reply_hdr(host, b);
		break;
	case 0x1125:
		if (hc_bastream(b[5], b))
			hc_reply_hdr(host, b);
		else
			hc_reply_err(host, b);
		break;
	case 0x1126:
		REG8(NO_ACK) = 1;
		MAC(0x27C) = 1000;
		if (b[8] != 8) {
			REG8(0x18AFC) = 1;
			ba_qen(b[8]);	/* stock passes b[8] */
		}
		hc_reply_len(host, b);
		break;
	case 0x1131:
		REG32(0x18C3C) = *(u32 *)(b + 8);
		hc_reply_hdr(host, b);
		break;
	case 0x1132: {
		u32 n = mac_380_count(), i;

		for (i = 0; i < n; i++)
			ht_opmode_set(i & 0xFF, b[8]);
		hc_reply_hdr(host, b);
		break;
	}
	case 0x1133:
		REG32(OPT_LEVEL) = b[8];
		hc_reply_hdr(host, b);
		break;
	case 0x1134:
		hc_1134(b);
		hc_reply_len(host, b);
		break;
	case 0x1135:
		hc_1135(b);
		hc_reply_hdr(host, b);
		break;
	case 0x1137: {
		u32 p = sta_find_ctx((const volatile u8 *)((u32)b + 8));

		if (p)
			os_memcpy(b + 0xE, (void *)(STA_RATES + REG8(p + 0xD) * 0x95 * 4 + 0x68), 0x1D0);
		hc_reply_len(host, b);
		break;
	}
	case 0x1143: {
		u32 p = sta_find_ctx((const volatile u8 *)((u32)b + 8));

		if (p && b[0xE] < 8)
			put16u(b + 0xF, ba_seq_get(p, b[0xE]));
		hc_reply_len(host, b);
		break;
	}
	case 0x1144:
		REG32(0x18B24) = *(u32 *)(b + 8);
		hc_reply_hdr(host, b);
		break;
	case 0x1146: {
		u32 v = *(u32 *)(b + 8) ? 1 : 0;

		ST32(RADIO_STATE, 0x160) = v;
		if (v)
			MAC(0x2D4) |= 0x10000;
		else
			MAC(0x2D4) &= ~0x10000u;
		hc_reply_hdr(host, b);
		break;
	}
	case 0x1147:
		if (*(u32 *)(b + 8)) {
			REG32(0x18B08) = *(u32 *)(b + 8);
			REG32(0x18B0C) = *(u32 *)(b + 0xC) ? *(u32 *)(b + 0xC) : 24;
		} else {
			REG32(0x18B08) = 0;
			REG32(0x18B0C) = 24;
		}
		hc_reply_len(host, b);
		break;
	case 0x1148:
		if (*(u32 *)(b + 8)) {
			dma_ch_cfg(3, 1, *(u32 *)(b + 8));
			REG32(0x18B20) = 1;
			REG32(0x18B3C) = *(u32 *)(b + 8);
		} else {
			dma_ch_off(3);
			REG32(0x18B20) = 0;
		}
		hc_reply_hdr(host, b);
		break;
	case 0x1149: {
		u32 n = mac_380_count(), i;

		for (i = 0; i < n; i++)
			csa_arm(i & 0xFF, b[8]);
		REG32(CUR_WIDTH) = b[8] ? 1 : 0;
		all_sta_init();
		hc_reply_hdr(host, b);
		break;
	}
	case 0x1150:
		REG32(0x187B4) = *(u32 *)(b + 8);
		hc_reply_hdr(host, b);
		break;
	case 0x1151:
		hc_1151(b);
		hc_reply_hdr(host, b);
		break;
	case 0x1152:
		REG8(NO_ACK) = b[8];
		hc_reply_hdr(host, b);
		break;
	case 0x1153:
		REG8(0x1C46E) = b[8];
		hc_reply_hdr(host, b);
		break;
	case 0x1154:
		hc_1154(b);
		hc_reply_hdr(host, b);
		break;
	case 0x1155:
		hc_getset(b, 0x15C);
		hc_reply_len(host, b);
		break;
	case 0x1157:
		if (REG32(0x18B1C))
			hc_reply_err(host, b);
		if (*(u16 *)(b + 8))
			cau_write_m4(*(u16 *)(b + 0xA), b[0xC]);
		else
			b[0xC] = cau_read_m4(*(u16 *)(b + 0xA));
		hc_reply_len(host, b);
		break;
	case 0x1158:
		hc_1158(b);
		hc_reply_len(host, b);
		break;
	case 0x1159:
		*(u32 *)(b + 8) = rx_gain_step();
		hc_reply_len(host, b);
		break;
	case 0x1160:
		hc_1160(b);
		hc_reply_len(host, b);
		break;
	case 0x1161:
		mac_ctx_init();
		hc_reply_len(host, b);
		break;
	case 0x1162: {
		u32 i;

		for (i = 0; (s32)*(u16 *)(b + 8) > (s32)i; i++) {
			*(volatile u16 *)(MAC_CTX + 12 * i + 0x15A) = 1;
			os_memcpy((void *)(MAC_CTX + 12 * i + 0x154), b + 6 * i + 0xA, 6);
		}
		hc_reply_len(host, b);
		break;
	}
	case 0x1163: {
		u32 v = *(u32 *)(b + 0xC);

		ST32(RADIO_STATE, 0x1D4) = v;
		if (v == 1)
			MAC(0x198) = (MAC(0x198) & ~0x60000u) | 0x40000;
		else if (v == 2)
			MAC(0x198) = (MAC(0x198) & ~0x60000u) | 0x20000;
		hc_reply_hdr(host, b);
		break;
	}
	case 0x1164:
		os_memcpy(b + 8, (void *)0x18BE4, 6);
		hc_reply_len(host, b);
		break;
	case 0x1165:
		REG32(0x18B18) = *(u32 *)(b + 8);
		hc_reply_len(host, b);
		break;
	case 0x1166:
		*(u32 *)(b + 8) = REG32(0x18B18);
		hc_reply_len(host, b);
		break;
	case 0x1168:
		hc_1168(b);
		hc_reply_len(host, b);
		break;
	case 0x1169:
		REG32(0x18B34) = b[8];
		hc_reply_len(host, b);
		break;
	case 0x116A:
		if (REG8(0x18A91)) {
			*(volatile u32 *)(b + 0xC) = ST32(RADIO_STATE, 0xF4);
			*(volatile u32 *)(b + 8) = 0;
		} else {
			*(volatile u32 *)(b + 8) = 1;
			*(volatile u16 *)(b + 6) = 1;
			*(volatile u16 *)(b + 2) = 12;
		}
		hc_reply_len(host, b);
		break;
	case 0x116B:
		if (REG8(0x18A91)) {
			b[0xA] = REG8(0x1C5D4);
			b[0xB] = REG8(0x1C5D7);
			os_memcpy(b + 0x10, (void *)(0x1C5D4 + *(u32 *)(b + 0xC) * 20 + 4), 20);
			*(volatile u16 *)(b + 8) = 0;
		} else {
			*(volatile u16 *)(b + 8) = 1;
			*(volatile u16 *)(b + 6) = 1;
			*(volatile u16 *)(b + 2) = 12;
		}
		hc_reply_len(host, b);
		break;
	case 0x1121:
		hc_1121(b);
		hc_reply_hdr(host, b);
		break;
	case 0x126:
		hc_126(b);
		hc_reply_hdr(host, b);
		break;
	case 0x1C:
		hc_preamble(b);
		hc_reply_hdr(host, b);
		break;
	default:			/* unknown command: result 2 */
		B16(0) = (*(u16 *)b & 0x7FFF) | 0x8000;
		B16(6) = 2;
		if (host >= 0x10000)
			dma_copy(2, host, (u32)b, 8, 2);
		break;
	}
	hif_c2c_set(4);
	return 4;
}
