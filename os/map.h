#ifndef OS_MAP_H
#define OS_MAP_H
/* The memory of the firmware: one name for each block that several files share.  A block that is not here is private to one file.
 * The layout is the one of the stock firmware: the host driver, the boot ROM and the data image (os/data) use some of these addresses.
 * Four of them have no "u": the sources add signed terms to them, and the compiler would not give the same code.
 * tools/mapnames.py puts the names in the sources and refuses a bare address, a bare offset of a named field, or a second name. */

/* --- registers --- */
#define MAC_REGS	0x8000A000u	/* the MAC */
#define MAC(o)		REG32(MAC_REGS + (o))
#define CLOCK_US	0x8000A600u	/* its free running clock, in microseconds */

/* --- services of the boot ROM (ARM state) --- */
#define ROM_MEMCLR	((void (*)(u32, u32))0xFFFF782C)
#define ROM_UDIV	((u32 (*)(u32, u32))0xFFFF79FC)
#define ROM_SDIV	((s32 (*)(s32, s32))0xFFFF7880)
#define ROM_IRQ_OFF	((u32 (*)(void))0xFFFF3E5C)	/* gives the former state */
#define ROM_IRQ_SET	((void (*)(u32))0xFFFF3E6C)

/* --- state blocks, data memory --- */
#define IRQ_DEPTH	0x18714u	/* nesting of irq_save */
#define DATA_PATH	0x18B64u	/* host link: rings, pools and thresholds of the frames sent and received */
#define EVENT_STATE	0x18C4Cu	/* MAC events: state marker, handler table at +0x24 */
#define AIRTIME		0x18D60	/* rate and airtime limits */
#define VHT_CLASSES	0x19158	/* rate class of a VHT rate: 5 bytes a width */
#define MAC_RATES	0x194A8	/* rate table 1 of the MAC, 12 bytes a rate: VHT, then HT and legacy */
#define RSSI_OFFSETS	0x1C5BC	/* 4 bytes a chain: signal offset of each band */
#define BOARD_RANGES	0x1CE7Cu	/* channel ranges of the board data */
#define BOARD_LIMITS	0x1E6BCu	/* power limits of the board data */
#define RADIO_STATE	0x1E758u	/* the radio: fields below and ST_* of os.h */
#define BSS_STA_COUNT	0x1E930u	/* byte per BSS: associated stations */
#define BSS_APMODE	0x1E960	/* word per BSS: mode set by SET_APMODE (0x1114) */
#define MAC_COUNTERS	0x1E9F0u	/* counters of the interrupt handler, read by GET_STAT (0x0014) */
#define MAC_CTX		0x1EB2Cu	/* the MAC context: queues, pools */
#define RX_COUNTERS	0x200C8u	/* counters of the frames received */
#define STA_TABLE	0x20304	/* stations, 276 bytes each */
#define STA_RATES	0x24938	/* their rate ladders, 596 bytes each */
#define BA_STREAMS	0x2E6B0u	/* block-ack streams, 1336 bytes each */
#define BA_CTRL		0x2FB90	/* control of a block-ack queue, 20 bytes each: +8 last frame, +12 in use */

/* --- state blocks, shared memory (SQRAM) --- */
#define HOST_CMD	0xC0002000u	/* mailbox and copy of the host command */
#define HOST_RINGS	0xC0002540u	/* addresses of the host rings */
#define RX_DROPS	0xC0003020u	/* counters of the frames dropped: too short to decrypt (3 words), too long, ... */
#define BSS_GLOBALS	0xC000307Cu	/* start flags, TIM limits */
#define TXQ_READ	0xC0003168	/* address of the read index of each hardware queue */
#define TXQ_WRITE	0xC00031A0	/* address of its write index */
#define BSS_SLOTS	0xC00031D8u	/* byte per interface number: its BSS */
#define DFS_STATE	0xC0004DD0u	/* radar detection: +0 PRI tolerance, +0x1C regulatory domain */
#define DMA_CHAINS	0xC00051E0u	/* two halves of a 1320-byte chain */
#define BA_STATIONS	0xC0005CD0	/* word per block-ack queue: the context of its station */
#define RX_RINGS	0xC00A92F8u	/* reception rings, 36 bytes each */
#define PEER_QUEUES	0xC00AB7F8u	/* power save queues, 92 bytes a station */
#define BCN_PENDING	0xC00ACFA8u	/* word per BSS: beacon to install */
#define BSS_TABLE	0xC00B1818u	/* BSS records, 319 bytes each */
#define HOST_IES	0xC00B2CF7	/* elements given by SET_IES (0x0127), 351 bytes a BSS */
#define RATE_WORDS	0xC00B577Cu	/* rate entries of 8 bytes: fixed rates, two for the management, then 160 bytes a station from +48 */

/* --- fields.  Named only when the driver or the code shows what they are for --- */
#define WMM_ON		(DATA_PATH + 0x00)	/* byte, SET_WMM_MODE (0x0123) */
#define NO_ACK		(DATA_PATH + 0x01)	/* byte, SET_NO_ACK (0x1152) */
#define RTS_THRESHOLD	(DATA_PATH + 0x0C)	/* word, RTS_THSD (0x0113) */
#define ERP_PROTECTION	(DATA_PATH + 0x10)	/* word: CTS before the OFDM and HT frames, bit 1 of the ERP information */
#define FIXED_RATE_ON	(DATA_PATH + 0x14)	/* word, SET_FIXED_RATE (0x0126) */
#define FIXED_RATE_LIST	(DATA_PATH + 0x18)	/* word: not one rate but the list of the command */
#define FIXED_RATE_TRIES	(DATA_PATH + 0x1C)	/* word: transmissions of that list, less one */
#define RETRY_LIMIT	(DATA_PATH + 0x20)	/* word: 14 */
#define SOFTAP_MODE	(DATA_PATH + 0x24)	/* word: 1 = access point; chooses the signature given to the driver */
#define DMA_CHAIN_HALF	(DATA_PATH + 0x28)	/* word: half of DMA_CHAINS in use */
#define RTS_ON		(DATA_PATH + 0x44)	/* word: 0 when the host gives a threshold of 0 */
#define TX_QUEUE_PICKED	(DATA_PATH + 0x64)	/* word: queue chosen by tx_pick_q, plus 5 for a BSS queue */
#define TX_POOL_LARGE	(DATA_PATH + 0x68)	/* word: pool of the 0xDAC-byte buffers */
#define TX_POOL_SMALL	(DATA_PATH + 0x6C)	/* word: pool of the 0x6A4-byte buffers */
#define TID_TO_AC	(DATA_PATH + 0xB8)	/* byte per TID: 0 BK, 1 BE, 2 VI, 3 VO */
#define OPT_LEVEL	(DATA_PATH + 0xDC)	/* word, SET_OPTIMIZATION_LEVEL (0x1133) */
#define OWN_MAC		(RADIO_STATE + 0x1E)	/* 6 bytes */
#define PREAMBLE_SHORT	(RADIO_STATE + 0x25)	/* byte, RADIO_CONTROL (0x001C) */
#define PREAMBLE_AUTO	(RADIO_STATE + 0x28)	/* word, the same command */
#define CUR_CHANNEL	(RADIO_STATE + 0xDC)	/* word */
#define CUR_BAND	(RADIO_STATE + 0xE4)	/* word: 0 = 2.4 GHz, 1 = 5 GHz */
#define CUR_WIDTH	(RADIO_STATE + 0xE8)	/* word: 0 = 20 MHz, 1 = 40, 4 = 80 */
#define BCN_INTERVALS	(RADIO_STATE + 0x164)	/* halfword per BSS */
#define BCN_INTERVAL_MIN	(RADIO_STATE + 0x1B4)	/* halfword: the shortest of them */
#endif
