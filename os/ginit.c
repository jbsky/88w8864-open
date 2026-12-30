/* ginit.c - initial values of the firmware's globals, set at boot instead of being loaded with
 * the image (data1d-k); os_boot calls globals_init after the data copy and the zero-init.  Each
 * value is set for its role (consumer named); the in-place data and SQRAM sources hold zeros
 * there.  Register addresses are the chip's (interface); a few values have no known role beyond
 * their consumer - they are marked "role unknown".
 */
#include "os.h"

/* buffer pool control block (bufpool.c): +16 free list head, +20 count, +22 free count,
 * +24 count, +26 buffer size, +28 buffer area; pool_init rebuilds the free list from +28 */
static void pool_def(u32 pool, u32 area, u32 count, u32 size)
{
	W(pool + 16) = area;
	H(pool + 20) = count;
	H(pool + 22) = count;
	H(pool + 24) = count;
	H(pool + 26) = size;
	W(pool + 28) = area;
}

static void radio_globals(void)
{
	u32 i;

	for (i = 0; i < 3; i++)			/* VHT MCS map per stream count (ratew): MCS 0..9 */
		H(0x18690 + 2 * i) = 0x3FF;	/* for 1..3 streams, none for 4 */
	for (i = 0; i < 4; i++) {
		W(0x18698 + 4 * i) = 0xA00 + 0x100 * i;	/* CAU register bank of RF chain i (rf_cal) */
		H(0x186A8 + 2 * i) = 400;		/* reference clock, 0.1 MHz units: 40 MHz (rf_chan2) */
	}
	for (i = 0; i < 8; i++)			/* 80 MHz value of RF regs 0x12F / 0x131 per chain */
		B(0x187A0 + i) = 0xF6;		/* (rf_80m_cfg) */
	W(0x18710) = 0xC0000000;		/* SQRAM base (mac_init) */
	B(0x18A90) = 4;				/* board data record count (board_parse) */
	/* RF registers of the per-band register lists (rf_chan): pairs (r, r + 0x10) */
	H(0x18AA4) = 0x67F; H(0x18AA6) = 0x68F; H(0x18AA8) = 0x6AE; H(0x18AAA) = 0x6BE;	/* 2.4 GHz */
	H(0x18AAC) = 0x687; H(0x18AAE) = 0x697; H(0x18AB0) = 0x6B6; H(0x18AB2) = 0x6C6;
	H(0x18AB4) = 0x682; H(0x18AB6) = 0x692; H(0x18AB8) = 0x6B1; H(0x18ABA) = 0x6C1;	/* 5 GHz */
	H(0x18ABC) = 0x68A; H(0x18ABE) = 0x69A; H(0x18AC0) = 0x6B9; H(0x18AC2) = 0x6C9;
	/* RF registers the board power words go to (pwr_brd_load), 2.4 GHz then 5 GHz */
	H(0x18AC4) = 0x3C4; H(0x18AC6) = 0x3F1; H(0x18AC8) = 0x3F3; H(0x18ACA) = 0x48C;
	H(0x18ACC) = 0x3C5; H(0x18ACE) = 0x3F2; H(0x18AD0) = 0x3F4; H(0x18AD2) = 0x48D;
	/* board byte-pair defaults, 8-byte entries (bdt_*: used when the board data has none) */
	W(0x18ADC) = 0x4F; W(0x18AE0) = 0x2F; W(0x18AE4) = 0x51; W(0x18AE8) = 0x39;
	W(0x18AEC) = 0x59; W(0x18AF0) = 0x34; W(0x18AF4) = 0x54; W(0x18AF8) = 0x34;
	/* VHT rate class table (rt_vht_cls): class = 4 + 4 x bandwidth + rate step (0..3, the
	 * 5th step = the 4th) */
	for (i = 0; i < 3; i++) {
		u32 k;

		for (k = 0; k < 5; k++)
			B(VHT_CLASSES + 5 * i + k) = 4 + 4 * i + (k < 4 ? k : 3);
	}
	for (i = 0; i < 16; i++)		/* per-rate power caps before the host loads any */
		H(0x19024 + 2 * i) = 0x1E;	/* (dpd_tbl_init sets the same) */
}

static void host_globals(void)
{
	u32 i;

	W(0x18B00) = 1;				/* role unknown (host commands) */
	W(0x18B0C) = 24;			/* host command 0x1111 default (24 when the host gives 0) */
	W(0x18B14) = 0x88888888;		/* role unknown (host commands) */
	W(0x18B24) = 1;
	W(0x18B2C) = 0xFFFFFFFF;
	W(0x18B34) = 1;
	for (i = 0; i < 8; i++)
		B(0x18B50 + i) = 0xFF;		/* BA sub-stream map, none (hostcmd BA_SUB) */
	B(0x18B66) = 0x14;			/* host interface state byte (role unknown) */
	H(RTS_THRESHOLD) = 2347;			/* RTS threshold: 802.11 default 2347 = off (host */
	H(0x18B72) = 0;				/* command 0x113 RTS_THSD; halfword: no literal) */
	W(RETRY_LIMIT) = 14;			/* command 0x201 sets 14 too */
	W(SOFTAP_MODE) = 1;
	W(RTS_ON) = 1;				/* RTS enabled (0x113 with threshold 0 clears it) */
	W(0x18BAC) = 0xFF;
	W(0x18BB4) = 0x20;
	W(0x18BBC) = 1;
	/* TX buffer pool 1 (thr3_create): 126 buffers of 0xDAC bytes at SQRAM 0xC0006358 */
	pool_def(0x18BFC, 0xC0006358, 126, 0xDAC);
	/* TID -> access category queue (0 BK, 1 BE, 2 VI, 3 VO; 802.11 UP -> AC for TID 0..7),
	 * then TIDs 8..15: 8, 9 -> queue 4, 10..13 -> BE, 14, 15 -> BK */
	B(TID_TO_AC) = 1; B(0x18C1D) = 0; B(0x18C1E) = 0; B(0x18C1F) = 1;
	B(0x18C20) = 2; B(0x18C21) = 2; B(0x18C22) = 3; B(0x18C23) = 3;
	B(0x18C24) = 4; B(0x18C25) = 4; B(0x18C26) = 1; B(0x18C27) = 1;
	B(0x18C28) = 1; B(0x18C29) = 1;
	B(EVENT_STATE) = 0xAA;			/* MAC event state marker (hostcmd reads, writes 0xAA) */
	/* TX queue configuration bytes 0x18D30.. (txsched / barq / txenq) - role unknown */
	W(0x18D30) = 0x0201100F; W(0x18D34) = 0x03030303; W(0x18D38) = 3;
	W(0x18D40) = 0xFF;			/* mailbox: nothing posted (mbox_wait) */
	/* rate / airtime state 0x18D60 (rate_lim, air_window): thresholds and limits */
	W(0x18D68) = 25; W(0x18D6C) = 75; W(0x18D70) = 40; W(0x18D74) = 60;
	W(0x18D78) = 20; W(0x18D7C) = 8; W(0x18D80) = 4; W(0x18D84) = 1704; W(0x18D88) = 110588;
	W(0x19004) = 24;			/* rate set size limit (rate_set_build) */
	W(0x19008) = 15;			/* management rate flags (rate.c) */
	W(0x19014) = 0xFFFFFFFF;		/* airtime tick timer not created yet (tick_tmr_init) */
	H(0x191E4) = 0xFF50;			/* role unknown */
	W(0x1920C) = 3;				/* antenna mask (rt_ant) */
	W(0x19210) = 0x294;			/* role unknown */
}

static void sqram_globals(void)
{
	u32 i;

	/* TX buffer pool 2: 31 buffers of 0x6A4 bytes at 0xC00727E8; peer pool: 192 x 0x14 bytes
	 * at 0xC00A93E8 (peer_pool_init) */
	pool_def(0xC0003000, 0xC00727E8, 31, 0x6A4);
	W(0xC0003058) = 1;			/* role unknown */
	pool_def(0xC000305C, 0xC00A93E8, 192, 0x14);
	B(0xC000307D) = 1;			/* BSS: first start pending (bss.c) */
	B(0xC0003081) = 0x90;			/* OUI 00:90:4C (pre-802.11n HT element) at */
	B(0xC0003082) = 0x4C;			/* 0xC0003080..82 */
	B(0xC0003084) = 0x17;			/* OUI 00:17:35 at 0xC0003083..85, compared with */
	B(0xC0003085) = 0x35;			/* vendor elements (leafmisc20) */
	W(0xC000308C) = 0xC00ACFE8;		/* list {head, tail, head} (mac_init) */
	W(0xC0003090) = 0xC00AD018;
	W(0xC0003094) = 0xC00ACFE8;
	for (i = 0; i < 6; i++)
		B(0xC00030DA + i) = 0xFF;	/* broadcast address */
	W(0xC0003104) = 0xC00AE428;		/* buffer pointer (role unknown) */
	W(0xC0003118) = 0x0F230202; W(0xC000311C) = 0x101; W(0xC0003120) = 1;	/* role unknown */
	W(0xC0003144) = 0x17;			/* management rate word (rt_mgmt_word) */
	H(0xC0004DBC) = 0xF4FA;			/* role unknown */
	B(DFS_STATE) = 32;			/* DFS PRI tolerance (dfs_pri_match) */
	W(0xC0004DEC) = 1;
	W(0xC0004DF0) = 80000;			/* DFS timer (dfs_start passes 80000) */
	for (i = 0; i < 3; i++)
		W(0xC0004DF4 + 4 * i) = 0x00FF00FF;	/* empty CAU (reg, value) lists */
	W(0xC0004E10) = 0x00FF00FF;		/* DFS detector CAU lists, empty (dfs_tbl_load) */
	W(0xC0004E14) = 0x00FF00FF;
	for (i = 0; i < 4; i++) {
		W(0xC0004EF0 + 4 * i) = 0xC0004F1C + 4 * i;	/* pointers to empty CAU lists */
		W(0xC0004F1C + 4 * i) = 0x00FF00FF;
	}
	W(0xC0004F10) = 0xC0004F18;
	W(0xC0004F18) = 0x00FF00FF;
}

void globals_init(void)
{
	radio_globals();
	host_globals();
	sqram_globals();
}
