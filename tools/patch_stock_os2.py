#!/usr/bin/env python3
"""patch_stock_os2.py - strangler harness v2: open-source modules placed in
chosen regions of the stock image.

Regions are either the appended area (CRC blocks at 0x30000; code must end
below ~0x30800, see PLL_LOCK_BISECTION.md) or the ITCM space of stock
functions proven dead in that configuration (fw_itcm.py dead_report), written
in place across blocks with CRCs recomputed.  One link, one linker script, so
modules call each other freely.

Usage: python3 patch_stock_os2.py <stock.bin> <out.bin> STEP
"""
import os
import re
import struct
import subprocess
import sys
import tempfile

from patch_stock import crc32_mpeg2, make_block, find_block_for_addr, patch_block, encode_branch
from patch_stock_locktrace import bl_decode, bl_encode
from fw_itcm import write_itcm, itcm_image, dead_report, literal_readers, inbound_keeps, blocks, PLAIN, make_frame
from os_build import build_obj, sections, data_sections

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
APPEND2 = (0x31000, 0x3B000)  # never written at run time (pattern probe, boot + traffic): 0x308E4 is the
                              # ROM kernel's first-unused pointer, only 0x3BEC0.. got written
SQINIT_SRC = 0x39000             # raw initial SQRAM data (step key 'sqinit'), in APPEND2, read once by os/boot.c
APPEND = (0x30000, 0x30760)   # 0x3076C.. is written by the ROM kernel at run time (measured)
_PRE = int(os.environ.get('OS_APPEND_PREPAD', '0'), 0)   # bisection aid: shift the appended code

# stock ARM start-up still executed (never in all.asm, which starts at 0x3C0): armlink scatter-load
# + LZ77 / copy / zero (0x40-0x144), cp15 MMU / caches / stacks (0x188-0x390), exception vectors
# (0x394-0x3B4, IRQ -> ROM 0xFFFF3C00), __user_initial_stackheap / semihosting exit / ROM veneers
# (0x185D8-0x18690).  Left in place until it is ported (step start1).
# Found by the scrub1 bisection (2026-12-01): main 0x5DE (reached through the offset word 0x174,
# never redirected) calls 0x3C0, which clears the ROM kernel RAM 0x3FE6C-0x40000 and installs
# its hooks from the pool 0x49C-0x4C7 ([0x3FEF4] = 0x188 cache set-up, [0x3FEF8] = fw_init,
# [0x3FEFC] = 0x3AC IRQ path); the IRQ vector 0x3AC calls the stock dispatcher 0xB4A
# (pool 0xBA4-0xBAB), whose first instruction precedes the push: all.asm starts it at 0xB4C.
# 0x3C0-0x4C7 as a whole: also the ROM re-entry 0x40C (reached by the veneer 0x18680) and the
# literal pool 0x434-0x48F of the cp15 / stack set-up 0x188-0x390 (bisection: scrubbing it hangs).
STARTUP_STOCK = [(0x200, 0x4C8), (0x185D8, 0x18690), (0x5DE, 0x5EC), (0xB4A, 0xBAC)]

CAU_ENTRIES = [
    (0xE430, 'cau_read'),
    (0xE494, 'cau_write'),
    (0xE390, 'cau_rd8'),
    (0xE3AA, 'cau_wr8'),
    (0xE300, 'cau_mode'),
    (0xE9D2, 'cau_wait'),
]
# region name -> (start, end); dead regions also list the stock function and
# the call sites that are retargeted away from it in the same STEP
# Code words the chip rewrites itself once the image is loaded, whatever the image: read live with
# regrdwr type 7 (tools/itcmdump.sh), the same values under the stock firmware and the open builds,
# found neither in the image nor in the driver (2026-12-02).  Code placed there runs corrupted
# (data1dk: rate_apply + 0x130 -> the TX dies once a block-ack session opens in STA mode).  A step
# with 'keepout' places nothing on them.
CHIP_PATCHED = (0x3A90, 0x5F54, 0xAA50, 0x1469C)
KEEPOUT = ()

REGIONS = {
    'r_vec': (0x0, 0x1FC),            # exception vectors + reset entry (os/vectors.S), plaintext block
    'append':  (APPEND[0] + _PRE, APPEND[1]),
    'append2': APPEND2,
    'f_dd54':  (0xDD54, 0xDFF2),      # stock 0xDD54 (only caller: 0x11F7E)
    'f_11f7e': (0x11F80, 0x12100),    # stock 0x11F7E (only caller: 0xE2E2)
    'f_cac8':  (0xCAC8, 0xCBF6),      # stock 0xCAC8 (only caller: 0x1209E in 0x11F7E)
    'f_11e5e': (0x11E60, 0x11F7E),    # stock 0x11E5E (only caller: 0x120A4 in 0x11F7E)
    'f_11e5e_11f7e': (0x11E60, 0x12100),  # both, contiguous
    'f_10f38': (0x10F38, 0x1110A),    # stock 0x10F38 (only caller: 0x117EE) - has a
                                      # literal pool shared with live code at 0x10FAC..0x10FEB
    'f_10f38b': (0x10FEC, 0x1110A),   # its part after that pool
    'f_10a10': (0x10A10, 0x10B9A),    # stock 0x10A10 (live caller 0x17D3C redirected)
    'f_10772': (0x10772, 0x10972),    # stock 0x10772 + 0x10898 (callers in replaced code)
    'f_105dc': (0x105DC, 0x10700),
    'f_10b9a': (0x10B9C, 0x10D90),    # stock 0x10B9A + 0x10CF4 + 0x10D2A
    'f_10db6': (0x10DB8, 0x10DE4),    # stock 0x10DB6
    'f_e292':  (0xE294, 0xE2F0),      # stock 0xE292 (test step pfxprobe only)
    # boot steps of 0xE292 (callers retargeted in step boot)
    'f_e988':  (0xE988, 0xE9D2),      # stock 0xE988 (0xE9D2 = cau_wait entry, kept)
    'f_11b1a': (0x11B1A, 0x11B40),    # stock 0x11B1A
    'f_11964': (0x11964, 0x11A8C),    # stock 0x11964 (0x11A8C: DTCM diag shadow)
    'f_f500':  (0xF500, 0xF71A),      # stock 0xF500
    'f_e810':  (0xE810, 0xE844),      # stock 0xE810
    'f_f4ca':  (0xF4CA, 0xF4E8),      # stock 0xF4CA (0xF4E8 live)
    'f_104a0': (0x104A0, 0x10518),    # stock 0x104A0
    'f_16456': (0x16456, 0x16488),    # stock 0x16456 + 0x16478
    'f_11dfc': (0x11DFC, 0x11E2A),    # stock 0x11DFC
    'f_e1be':  (0xE1BE, 0xE300),      # 0xE1BE 0xE274 0xE286 0xE292 + their pool
    'f_11e2a': (0x11E2A, 0x11E5E),    # stock 0x11E2A
    'f_171a4': (0x171A4, 0x171CA),    # stock 0x171A4 (code only; pool kept)
    'f_16c64': (0x16C64, 0x16C9E),    # stock 0x16C64 (code only)
    'f_124dc': (0x124DC, 0x124FC),    # stock 0x124DC + 0x124E0 (code only)
    'f_ef94':  (0xEF94, 0xEFBC),      # stock 0xEF94
    'f_12dd0': (0x12DD0, 0x12E42),    # stock 0x12DD0
    'f_18028': (0x18028, 0x18084),    # stock 0x18028 (host tx-power limits); its word
    'f_18028b': (0x18088, 0x180C8),   # 0x18084 is a literal of live 0x17C96
    'f_17a1c': (0x17A1C, 0x17A5E),    # stock 0x17A1C (+ unreferenced split 0x17A1E)
    'f_14baa': (0x14BAA, 0x15F0A),    # board-data record handlers + walker 0x14BAA..0x15E9C
    'f_15f38': (0x15F38, 0x160FE),    # board parser 0x15F38, 0x16048, 0x1604C, 0x16084..
    'f_b758': (0xB758, 0xB99C),
    'f_dff2': (0xDFF2, 0xE1BE),
    'f_e394': (0xE394, 0xE3AA),
    'f_e3ae': (0xE3AE, 0xE3C4),
    'f_e3c8': (0xE3C8, 0xE430),
    'f_e434': (0xE434, 0xE494),
    'f_e498': (0xE498, 0xE5F6),
    'f_175e6': (0x175E6, 0x176BA),
    'f_1778e': (0x1778E, 0x1782C),
    'f_178ba': (0x178BA, 0x1794A),
    'f_14a60': (0x14A60, 0x14B2C),
    'f_1062':  (0x1062, 0x2AAA),      # stock host command dispatcher
    'f_c28':   (0xC28, 0x1062),       # BASTREAM handler
    'f_1444e': (0x1444E, 0x14496),    # Block-Ack engine (0x14496 still has a stock caller)
    'f_144dc': (0x144DC, 0x1481E),
    'f_7638':  (0x7638, 0x7820),      # key remove / install
    'f_860e':  (0x860E, 0x8756),      # station add
    'f_97c0':  (0x97C0, 0x99A4),      # BSS start
    'f_9a88':  (0x9A88, 0x9B30),      # queue config
    'f_b00a':  (0xB00A, 0xB058),      # rate table helpers (0xB058 still has a stock caller)
    'f_b07e':  (0xB07E, 0xB136),
    'f_b6a2':  (0xB6A2, 0xB6E4),
    'f_135b2': (0x135B2, 0x136A0),    # BA reorder clear
    'f_14956': (0x14956, 0x149D0),    # BA engine reset
    'f_7d8a': (0x7D8A, 0x7E52),      # station insert
    'f_7fea': (0x7FEA, 0x808E),      # station remove
    'f_82c8': (0x82C8, 0x860E),      # station ctx / rate block / HT rates
    'f_8756': (0x8756, 0x8776),      # station ids, tid word
    'f_8c6c': (0x8C6C, 0x8EBA),      # BSS rate IEs, preamble, capability
    'f_f0a0': (0xF0A0, 0xF0DE),      # BA table write
    'f_f764': (0xF764, 0xF78C),      # MAC address
    'f_fc6c': (0xFC6C, 0xFC86),
    'f_fd74': (0xFD74, 0xFD88),
    'f_f4e8': (0xF4E8, 0xF500),
    'f_164d8': (0x164D8, 0x164EA),
    'f_13204': (0x13204, 0x1320E),
    'f_5162': (0x5162, 0x516C),
    'f_bac': (0xBAC, 0xBBE),
    'f_10174': (0x10174, 0x1019A),      # BSS MAC
    'f_10262': (0x10262, 0x10296),      # own MAC
    'f_1216a': (0x1216A, 0x12182),      # dead (only rf_orch.S)
    'f_1072a': (0x1072A, 0x10742),      # dead (only rf_orch.S)
    'f_105c2': (0x105C2, 0x105DC),      # dead (rf_table is open)
    'f_1619c': (0x1619C, 0x163DE),      # CAM add / evict
    'f_16116': (0x16116, 0x1619C),      # CAM init
    'f_99a4': (0x99A4, 0x9A58),      # channel -> centre
    'f_7e52': (0x7E52, 0x7EE8),      # station unlink
    'f_87d2': (0x87D2, 0x8846),      # station queues flush
    'f_10174b': (0x10174, 0x10262),      # BSS MAC / stop / hw start
    'f_fd00': (0xFD00, 0xFD74),      # DTIM
    'f_f7a6': (0xF7A6, 0xF7CE),      # MAC 0x528
    'f_f71a': (0xF71A, 0xF764),      # SSID
    'f_7f40': (0x7F40, 0x7F7A),      # station MAC list
    'f_ed34': (0xED34, 0xED52),
    'f_f432': (0xF432, 0xF464),      # slot timing
    'f_7b66': (0x7B66, 0x7B9E),      # list alloc
    'f_7bfe': (0x7BFE, 0x7C50),      # list unlink
    'f_10070': (0x10070, 0x10174),      # BSS MAC block
    'f_fe74': (0xFE74, 0xFEE8),      # BSS enable
    'f_ff94': (0xFF94, 0x10028),      # BSS disable
    'f_16488': (0x16488, 0x164D8),      # BA queue map
    'f_16526': (0x16526, 0x1655C),      # BA queue enable
    'f_1233c': (0x1233C, 0x12376),      # host ring helpers
    'f_ad42': (0xAD42, 0xAD46),
    'f_1320ee': (0x13212, 0x132FA),      # body of a redirected function
    'f_10296e': (0x1029A, 0x1036C),      # body of a redirected function
    'f_f1f8e': (0xF1FC, 0xF278),      # body of a redirected function
    'f_ea38e': (0xEA3C, 0xEA54),      # body of a redirected function
    'f_ea54e': (0xEA58, 0xEA92),      # body of a redirected function
    'f_ea92e': (0xEA96, 0xEAD4),      # body of a redirected function (0xEAD4 stays: st callback [0x11C])
    'f_eafa':  (0xEAFA, 0xECB6),      # tx power table fill (only callers: 0xECB6/0xECD2)
    'f_ecb6e': (0xECBA, 0xECD2),      # body of a redirected function
    'f_ecd2e': (0xECD6, 0xED18),      # body of a redirected function
    'f_ed68e': (0xED6C, 0xEE0A),      # body of a redirected function
    'f_eee4e': (0xEEE8, 0xEF3E),      # body of a redirected function
    'f_16830e': (0x16834, 0x16908),   # body of a redirected function
    'f_16908e': (0x1690C, 0x169A6),   # body of a redirected function
    'f_1293ce': (0x12940, 0x129B2),   # body of a redirected function
    'f_129b2e': (0x129B6, 0x12A4C),   # body of a redirected function
    'f_12a4ce': (0x12A50, 0x12B62),   # body of a redirected function (its pool 0x12B34 is shared)
    'f_12b62e': (0x12B66, 0x12D94),   # body of a redirected function
    'f_9d38e': (0x9D3C, 0x9D4C),      # body of a redirected function
    'f_9d94e': (0x9D98, 0x9EA0),      # body of a redirected function
    'f_9ebae': (0x9EBE, 0x9F42),      # body of a redirected function
    'f_13f36e': (0x13F3A, 0x13FD2),   # body of a redirected function
    'f_1349ee': (0x134A2, 0x13518),   # body of a redirected function
    'f_b5d4e': (0xB5D8, 0xB5F4),      # body of a redirected function
    'f_16b8ce': (0x16B90, 0x16C18),   # body of a redirected function
    'f_10376e': (0x1037A, 0x103E2),   # body of a redirected function
    'f_f278e': (0xF27C, 0xF2D4),      # body of a redirected function
    'f_63c2e': (0x63C6, 0x6440),      # body of a redirected function
    'f_56dee': (0x56E2, 0x5738),      # body of a redirected function
    'f_7c5ee': (0x7C62, 0x7CB6),      # body of a redirected function
    'f_868e':  (0x86C, 0x88C),        # body of a redirected function (irq_save)
    'f_88ce':  (0x890, 0x8B4),        # body of a redirected function (irq_restore)
    'f_77ae':  (0x77E, 0x7B8),        # body of a redirected function
    'f_8b4e':  (0x8B8, 0x8CC),        # body of a redirected function
    'f_934e':  (0x938, 0x95A),        # body of a redirected function
    'f_f9bce': (0xF9C0, 0xF9FA),      # body of a redirected function
    'f_f9fae': (0xF9FE, 0xFA2C),      # body of a redirected function
    'f_fa2ce': (0xFA30, 0xFA6E),      # body of a redirected function
    'f_fa6ee': (0xFA72, 0xFAC2),      # body of a redirected function
    'f_12530e': (0x12534, 0x1255E),   # body of a redirected function
    'f_12586e': (0x1258A, 0x125C0),   # body of a redirected function
    'f_731ce': (0x7320, 0x736C),      # body of a redirected function
    'f_54e0e': (0x54E4, 0x5636),      # body of a redirected function
    # reclaimed (leaf20): stock code unreachable since earlier steps, never freed
    'r_8cc': (0x8CC, 0x8DE),
    'r_95a': (0x95A, 0x984),
    'r_bc8': (0xBC8, 0xBE8),
    'r_be8': (0xBE8, 0xC08),
    'r_c08': (0xC08, 0xC28),
    'r_808e': (0x808E, 0x8098),
    'r_8098': (0x8098, 0x80B0),
    'r_97b2': (0x97B2, 0x97C0),
    'r_9d4c': (0x9D4C, 0x9D94),
    'r_9ea0': (0x9EA0, 0x9EA8),
    'r_b5f4': (0xB5F4, 0xB65A),
    'r_bfa8': (0xBFA8, 0xC028),
    'r_c448': (0xC448, 0xC450),
    'r_cbf6': (0xCBF6, 0xCC34),
    'r_e844': (0xE844, 0xE868),
    'r_e8b0': (0xE8B0, 0xE8E6),
    'r_e92e': (0xE92E, 0xE988),
    'r_e9d2': (0xE9D2, 0xE9E4),
    'r_e9e4': (0xE9E4, 0xE9FC),
    'r_ead4': (0xEAD4, 0xEAFA),
    'r_ed18': (0xED18, 0xED34),
    'r_ee0a': (0xEE0A, 0xEE40),
    'r_eecc': (0xEECC, 0xEEE4),
    'r_f418': (0xF418, 0xF432),
    'r_f78c': (0xF78C, 0xF7A6),
    'r_fbf6': (0xFBF6, 0xFC0E),
    'r_fc0e': (0xFC0E, 0xFC26),
    'r_fc26': (0xFC26, 0xFC32),
    'r_fd88': (0xFD88, 0xFDA4),
    'r_fda4': (0xFDA4, 0xFDBE),
    'r_10028': (0x10028, 0x10044),
    'r_1036c': (0x1036C, 0x10376),
    'r_105b0': (0x105B0, 0x105BA),
    'r_105ba': (0x105BA, 0x105C2),
    'r_10700': (0x10700, 0x10716),
    'r_10716': (0x10716, 0x1072A),
    'r_10742': (0x10742, 0x10772),
    'r_10de4': (0x10DE4, 0x10E48),
    'r_10e48': (0x10E48, 0x10EA8),
    'r_10ea8': (0x10EA8, 0x10EC8),
    'r_10ec8': (0x10EC8, 0x10EE0),
    'r_10f38': (0x10F38, 0x10FEC),
    'r_118de': (0x118DE, 0x118F8),
    'r_118f8': (0x118F8, 0x11964),
    'r_12182': (0x12182, 0x121A6),
    'r_121a6': (0x121A6, 0x121C8),
    'r_122bc': (0x122BC, 0x122CC),
    'r_124b2': (0x124B2, 0x124BA),
    'r_124ba': (0x124BA, 0x124C2),
    'r_14b2c': (0x14B2C, 0x14B44),
    'r_14b44': (0x14B44, 0x14B52),
    'r_163de': (0x163DE, 0x163FC),
    'r_163fc': (0x163FC, 0x16438),
    'r_1643e': (0x1643E, 0x16456),
    'r_16c18': (0x16C18, 0x16C24),
    'r_1729e': (0x1729E, 0x172CC),
    'r_172cc': (0x172CC, 0x172FA),
    'r_172fa': (0x172FA, 0x17322),
    'r_17322': (0x17322, 0x17356),
    'r_17356': (0x17356, 0x1737E),
    'r_1737e': (0x1737E, 0x173AC),
    'r_173ac': (0x173AC, 0x173DA),
    'r_1740e': (0x1740E, 0x17416),
    'r_17416': (0x17416, 0x1741E),
    'r_1741e': (0x1741E, 0x17426),
    'r_17426': (0x17426, 0x17430),
    'r_1743a': (0x1743A, 0x17444),
    'r_17444': (0x17444, 0x1744E),
    'r_1744e': (0x1744E, 0x17458),
    'r_17458': (0x17458, 0x17460),
    'r_17460': (0x17460, 0x17474),
    'r_17488': (0x17488, 0x17492),
    'r_17492': (0x17492, 0x1749C),
    'r_1749c': (0x1749C, 0x174A6),
    'r_174a6': (0x174A6, 0x174AE),
    'r_174ae': (0x174AE, 0x174BA),
    'r_174c6': (0x174C6, 0x174D0),
    'r_174d0': (0x174D0, 0x174DC),
    'r_174e8': (0x174E8, 0x174F2),
    'r_174f2': (0x174F2, 0x17530),
    'r_17530': (0x17530, 0x17570),
    'r_17570': (0x17570, 0x1757A),
    'r_1757a': (0x1757A, 0x175B0),
    'r_17a5e': (0x17A5E, 0x17A92),
    'r_17b48': (0x17B48, 0x17B62),
    'f_622e':  (0x626, 0x660),        # body of a redirected function
    'f_69ee':  (0x6A2, 0x70E),        # body of a redirected function
    'f_a66e':  (0xA6A, 0xAAE),        # body of a redirected function
    'f_aaee':  (0xAB2, 0xB04),        # body of a redirected function
    'f_7f7ae': (0x7F7E, 0x7FEA),      # body of a redirected function
    'f_1302ce': (0x13030, 0x1307A),   # body of a redirected function
    'f_f2d4e': (0xF2D8, 0xF31A),      # body of a redirected function
    'f_622e':  (0x626, 0x660),        # body of a redirected function
    'f_69ee':  (0x6A2, 0x70E),        # body of a redirected function
    'f_13100e': (0x13104, 0x131D6),   # body of a redirected function
    'f_b136e': (0xB13A, 0xB1E4),      # body of a redirected function
    'f_7820e': (0x7824, 0x7862),      # body of a redirected function
    'f_7862e': (0x7866, 0x78A8),      # body of a redirected function
    'f_78a8e': (0x78AC, 0x78D2),      # body of a redirected function
    'f_17f1ee': (0x17F22, 0x17F52),   # body of a redirected function
    'f_17f52e': (0x17F56, 0x17F8A),   # body of a redirected function
    'f_17f8ae': (0x17F8E, 0x17FBC),   # body of a redirected function
    'f_17fbce': (0x17FC0, 0x18000),   # body of a redirected function
    'f_16e48e': (0x16E4C, 0x16E92),   # body of a redirected function
    'f_ae92e': (0xAE96, 0xAEDA),      # body of a redirected function
    'f_f14ee': (0xF152, 0xF190),      # body of a redirected function
    'f_3baae': (0x3BAE, 0x3BE6),      # body of a redirected function
    'f_18118e': (0x1811C, 0x1818C),   # body of a redirected function
    'f_b2e0e': (0xB2E4, 0xB318),      # body of a redirected function
    'f_14924e': (0x14928, 0x14956),   # body of a redirected function
    'f_6dd0e': (0x6DD4, 0x6E02),      # body of a redirected function
    'f_7b9ee': (0x7BA2, 0x7BCE),      # body of a redirected function
    'f_1666ee': (0x16672, 0x1669A),   # body of a redirected function
    'f_1669ae': (0x1669E, 0x166BC),   # body of a redirected function
    'f_166bce': (0x166C0, 0x166E2),   # body of a redirected function
    'f_166e2e': (0x166E6, 0x16704),   # body of a redirected function
    'f_1255ee': (0x12562, 0x12586),   # body of a redirected function
    'f_ae6ce': (0xAE70, 0xAE92),   # body of a redirected function
    'f_89e4e': (0x89E8, 0x8A04),   # body of a redirected function
    'f_548ce': (0x5490, 0x54AC),   # body of a redirected function
    'f_f3f2e': (0xF3F6, 0xF40C),   # body of a redirected function
    'f_103e2e': (0x103E6, 0x103F8),   # body of a redirected function
    'f_124c2e': (0x124C6, 0x124D8),   # body of a redirected function
    'f_b588e': (0xB58C, 0xB5A0),   # body of a redirected function
    'f_b5a0e': (0xB5A4, 0xB5BA),   # body of a redirected function
    'f_b5bae': (0xB5BE, 0xB5D4),   # body of a redirected function
    'f_8194e': (0x8198, 0x81AC),   # body of a redirected function
    'f_7eae': (0x7EE, 0x802),   # body of a redirected function
    'f_802e': (0x806, 0x81A),   # body of a redirected function
    'f_906e': (0x90A, 0x91E),   # body of a redirected function
    'f_96a0e': (0x96A4, 0x97A2),      # body of a redirected function
    'f_f190e': (0xF194, 0xF1F8),      # body of a redirected function
    'f_180c8e': (0x180D0, 0x18118),   # ARM signed 64-bit division body (stub 8 B)
    'f_18190e': (0x18198, 0x18218),   # ARM memcpy body
    'f_18218e': (0x18220, 0x18228),   # ARM memset head
    'f_1822ce': (0x18234, 0x18268),   # ARM memclr / memset body
    'f_1826ce': (0x18274, 0x182E8),   # ARM aligned memcpy body
    'f_182e8': (0x182E8, 0x185D8),    # ARM unsigned 64-bit division + its table (only 0x180F0 called it)
    'f_7d18e': (0x7D1C, 0x7D8A),   # body of a redirected function
    'f_757ce': (0x7580, 0x761E),   # body of a redirected function
    'f_903ce': (0x9040, 0x90CE),   # body of a redirected function
    'f_888ae': (0x888E, 0x8928),   # body of a redirected function
    'f_13442e': (0x13446, 0x1349A),   # body of a redirected function
    'f_13518e': (0x1351C, 0x135A6),   # body of a redirected function
    'f_169a6e': (0x169AA, 0x16B3E),   # body of a redirected function
    'f_132fae': (0x132FE, 0x13420),   # body of a redirected function
    'f_9c6ce': (0x9C70, 0x9C98),   # body of a redirected function
    'f_9c98e': (0x9C9C, 0x9CC4),   # body of a redirected function
    'f_9cc4e': (0x9CC8, 0x9CFC),   # body of a redirected function
    'f_9cfce': (0x9D00, 0x9D32),   # body of a redirected function
    'f_8928e': (0x892C, 0x8942),   # body of a redirected function
    'f_8942e': (0x8946, 0x8958),   # body of a redirected function
    'f_8958e': (0x895C, 0x897C),   # body of a redirected function
    'f_897ce': (0x8980, 0x89AC),   # body of a redirected function
    'f_89ace': (0x89B0, 0x89C8),   # body of a redirected function
    'f_89c8e': (0x89CC, 0x89E4),   # body of a redirected function
    'f_12d9ee': (0x12DA2, 0x12DD0),   # body of a redirected function
    'f_6d74e': (0x6D78, 0x6DA0),   # body of a redirected function
    'f_18000e': (0x18004, 0x18028),   # body of a redirected function
    'f_efbce': (0xEFC0, 0xEFD2),   # body of a redirected function
    'f_81e8e': (0x81EC, 0x81FE),   # body of a redirected function
    'f_81fee': (0x8202, 0x8212),   # body of a redirected function
    'f_91ee': (0x922, 0x934),   # body of a redirected function
    'f_8dee': (0x8E2, 0x8F4),   # body of a redirected function
    'f_8f4e': (0x8F8, 0x906),   # body of a redirected function
    'f_1387ee': (0x13882, 0x13992),   # body of a redirected function
    'f_2b70e': (0x2B74, 0x2BAC),   # body of a redirected function
    'f_78d2e': (0x78D6, 0x7918),   # body of a redirected function
    'f_16b3ee': (0x16B42, 0x16B8C),   # body of a redirected function
    'f_736ce': (0x7370, 0x73AE),   # body of a redirected function
    'f_7ee8e': (0x7EEC, 0x7F02),   # body of a redirected function
    'f_8858e': (0x885C, 0x887C),   # body of a redirected function
    'f_887ce': (0x8880, 0x888A),   # body of a redirected function
    'f_17afee': (0x17B02, 0x17B04),   # body of a redirected function
    'f_16438e': (0x1643C, 0x1643E),   # body of a redirected function
    'f_792ce': (0x7930, 0x7938),   # body of a redirected function
    'f_aedae': (0xAEDE, 0xAF20),   # body of a redirected function
    'f_2c78e': (0x2C7C, 0x2CB2),   # body of a redirected function
    'f_8ebae': (0x8EBE, 0x8EDE),   # body of a redirected function
    'f_131d8e': (0x131DC, 0x13204),   # body of a redirected function
    'f_8a04e': (0x8A08, 0x8C1E),   # body of a redirected function
    'f_16ca8e': (0x16CAC, 0x16E48),   # body of a redirected function
    'f_3a78e': (0x3A7C, 0x3BAA),   # body of a redirected function
    'f_af20e': (0xAF24, 0xAFDA),   # body of a redirected function
    'f_9f42e': (0x9F46, 0x9FE6),   # body of a redirected function
    'f_7a3ae': (0x7A3E, 0x7A60),   # body of a redirected function
    'f_7b2ce': (0x7B30, 0x7B4E),   # body of a redirected function
    'f_7a60e': (0x7A64, 0x7AA6),   # body of a redirected function
    'f_90cee': (0x90D2, 0x90F4),   # body of a redirected function
    'f_8edee': (0x8EE2, 0x8F46),   # body of a redirected function
    'f_8f94e': (0x8F98, 0x8FFC),   # body of a redirected function
    'f_f31ae': (0xF31E, 0xF380),   # body of a redirected function
    'f_139b4e': (0x139B8, 0x13A54),   # body of a redirected function
    'f_12e42e': (0x12E46, 0x12F50),   # body of a redirected function
    'f_12f90e': (0x12F94, 0x13012),   # body of a redirected function
    'f_7938e': (0x793C, 0x79CC),   # body of a redirected function
    'f_136a0e': (0x136A4, 0x1371A),   # body of a redirected function
    'f_fac2e': (0xFAC6, 0xFBF6),   # body of a redirected function
    'f_5738e': (0x573C, 0x58B4),   # body of a redirected function
    'f_f802e': (0xF806, 0xF9BC),   # body of a redirected function
    'f_3448e': (0x344C, 0x3486),   # body of a redirected function
    'f_90f4e': (0x90F8, 0x9490),   # body of a redirected function
    'f_79cce': (0x79D0, 0x7A0A),   # body of a redirected function
    'f_97a2e': (0x97A6, 0x97B2),   # body of a redirected function
    'f_f090e': (0xF094, 0xF0A0),   # body of a redirected function
    'f_10424e': (0x10428, 0x10434),   # body of a redirected function
    'f_f040e': (0xF044, 0xF066),   # body of a redirected function
    'f_7b1ae': (0x7B1E, 0x7B2C),   # body of a redirected function
    'f_7b5ce': (0x7B60, 0x7B66),   # body of a redirected function
    'f_7aa6e': (0x7AAA, 0x7ADE),   # body of a redirected function
    'f_105c2e': (0x105C6, 0x105DC),   # body of a redirected function
    'f_13a54e': (0x13A58, 0x13F36),   # body of a redirected function
    'f_5172e': (0x5176, 0x51D8),   # body of a redirected function
    'f_4cb6e': (0x4CBA, 0x4D56),   # body of a redirected function
    'f_142f6e': (0x142FA, 0x1444E),   # body of a redirected function
    'f_5354e': (0x5358, 0x53EC),   # body of a redirected function
    'f_16eeee': (0x16EF2, 0x16F5E),   # body of a redirected function
    'f_16f5ee': (0x16F62, 0x16FAE),   # body of a redirected function
    'f_5242e': (0x5246, 0x533C),   # body of a redirected function
    'f_5cd0e': (0x5CD4, 0x5E1E),   # body of a redirected function
    'f_2cb2e': (0x2CB6, 0x31C8),   # body of a redirected function
    'f_8212e': (0x8216, 0x82C8),   # body of a redirected function
    'f_efd2e': (0xEFD6, 0xF028),   # body of a redirected function
    'f_123e4e': (0x123E8, 0x12458),   # body of a redirected function
    'f_13fd2e': (0x13FD6, 0x14026),   # body of a redirected function
    'f_8f46e': (0x8F4A, 0x8F94),   # body of a redirected function
    'f_8c1ee': (0x8C22, 0x8C44),   # body of a redirected function
    'f_10044e': (0x10048, 0x10070),   # body of a redirected function
    'f_3be6e': (0x3BEA, 0x3C1C),   # body of a redirected function
    'f_8110e': (0x8114, 0x814A),   # body of a redirected function
    'f_814ae': (0x814E, 0x818A),   # body of a redirected function
    'f_9a58e': (0x9A5C, 0x9A88),   # body of a redirected function
    'f_103f8e': (0x103FC, 0x10424),   # body of a redirected function
    'f_123ace': (0x123B0, 0x123E4),   # body of a redirected function
    'f_7a0ae': (0x7A0E, 0x7A3A),   # body of a redirected function
    'f_2c5ce': (0x2C60, 0x2C74),   # body of a redirected function
    'f_8780e': (0x8784, 0x8792),   # body of a redirected function
    'f_2c40e': (0x2C44, 0x2C4C),   # body of a redirected function
    'f_9ea8e': (0x9EAC, 0x9EBA),   # body of a redirected function
    'f_31cae': (0x31CE, 0x31D6),   # body of a redirected function
    'f_10434e': (0x10438, 0x10440),   # body of a redirected function
    'f_58b4e': (0x58B8, 0x5BC2),   # body of a redirected function
    'f_5bc2e': (0x5BC6, 0x5CD0),   # body of a redirected function
    'f_31d6e': (0x31DA, 0x33CE),   # body of a redirected function
    'f_3486e': (0x348A, 0x3A78),   # body of a redirected function
    'f_4c8e': (0x4CC, 0x4DA),   # body of a redirected function
    'f_1371ae': (0x1371E, 0x1387E),   # body of a redirected function
    'f_5e1ee': (0x5E22, 0x61D4),   # body of a redirected function
    'f_3c1ce': (0x3C20, 0x424E),   # body of a redirected function
    'f_6440e': (0x6444, 0x6AC8),   # body of a redirected function
    'f_81ace': (0x81B0, 0x81E8),   # body of a redirected function
    'f_9fe6e': (0x9FEA, 0xA152),   # body of a redirected function
    'f_a45ae': (0xA45E, 0xA536),   # body of a redirected function
    'f_a536e': (0xA53A, 0xA9F6),   # body of a redirected function
    'f_12210e': (0x12214, 0x12228),   # body of a redirected function
    'f_121c8e': (0x121CC, 0x12210),   # body of a redirected function
    'f_1216ae': (0x1216E, 0x12182),   # body of a redirected function
    'f_1072ae': (0x1072E, 0x10742),   # body of a redirected function
    'f_b1e4e': (0xB1E8, 0xB1F8),   # body of a redirected function
    'f_b576e': (0xB57A, 0xB588),   # body of a redirected function
    'f_f40ce': (0xF410, 0xF418),   # body of a redirected function
    'f_14a56e': (0x14A5A, 0x14A60),   # body of a redirected function
    'f_f3eae': (0xF3EE, 0xF3F2),   # body of a redirected function
    'f_7924e': (0x7928, 0x792C),   # body of a redirected function
    'f_17aece': (0x17AF0, 0x17AF2),   # body of a redirected function
    'f_17af2e': (0x17AF6, 0x17AF8),   # body of a redirected function
    'f_17af8e': (0x17AFC, 0x17AFE),   # body of a redirected function
    'f_14a50e': (0x14A54, 0x14A56),   # body of a redirected function
    'f_fc32e': (0xFC36, 0xFC4C),   # body of a redirected function (0xFC34 = bogus root)
    'f_11796e': (0x1179A, 0x118DE),   # body of a redirected function
    'f_9490e': (0x9494, 0x9518),   # body of a redirected function (0x9492 = bogus root)
    'f_9518e': (0x951C, 0x955E),   # body of a redirected function
    'f_955ee': (0x9562, 0x956E),   # body of a redirected function
    'f_956ee': (0x9572, 0x96A0),   # body of a redirected function
    'f_5636e': (0x563A, 0x5690),   # body of a redirected function (0x5638 = bogus root)
    'f_5690e': (0x5694, 0x56DE),   # body of a redirected function
    'f_11b4ee': (0x11B52, 0x11DFC),   # body of a redirected function
    'f_b1f8e': (0xB1FC, 0xB27E),   # body of a redirected function (0xB1FA = bogus root)
    'f_a152e': (0xA156, 0xA444),   # body of a redirected function
    'f_b27ee': (0xB282, 0xB29E),   # body of a redirected function
    'f_a444e': (0xA448, 0xA45A),   # body of a redirected function
    'f_6e2ee': (0x6E32, 0x724C),   # body of a redirected function (0x724C = live handler, data table 0x18CB0)
    'f_6ac8e': (0x6ACC, 0x6D74),   # body of a redirected function (0x6B9E = bogus root)
    'f_61d4e': (0x61D8, 0x63C2),   # body of a redirected function
    'f_43bee': (0x43C2, 0x45A2),   # body of a redirected function
    'f_33e4e': (0x33E8, 0x3448),   # body of a redirected function
    'f_f066e': (0xF06A, 0xF090),   # body of a redirected function
    'f_10440e': (0x10444, 0x104A0),   # body of a redirected function
    'f_4c70e': (0x4C74, 0x4CB6),   # body of a redirected function
    'f_4b70e': (0x4B74, 0x4C54),   # body of a redirected function
    'f_4c54e': (0x4C58, 0x4C70),   # body of a redirected function
    'f_4d5ae': (0x4D5E, 0x4E0E),   # body of a redirected function
    'f_45a2e': (0x45A6, 0x48F4),   # body of a redirected function
    'f_48f4e': (0x48F8, 0x4B70),   # body of a redirected function
    'f_424ee': (0x4252, 0x43BE),   # body of a redirected function
    'f_4e0ee': (0x4E12, 0x50A8),   # body of a redirected function
    'f_14b8ee': (0x14B92, 0x14BAA),   # body of a redirected function
    'f_17430e': (0x17434, 0x1743A),   # body of a redirected function
    'f_17b04e': (0x17B08, 0x17B1C),   # body of a redirected function
    'f_11b40e': (0x11B44, 0x11B48),   # body of a redirected function
    'f_17b1ce': (0x17B20, 0x17B3C),   # body of a redirected function
    'f_10d90e': (0x10D94, 0x10DB4),   # body of a redirected function
    'f_17530e': (0x17534, 0x17570),   # body of a redirected function
    'f_175b0e': (0x175B4, 0x175E6),   # body of a redirected function
    'f_176bae': (0x176BE, 0x17722),   # body of a redirected function
    'f_17722e': (0x17726, 0x17772),   # body of a redirected function
    'f_1782ce': (0x17830, 0x178A0),   # body of a redirected function
    'f_1794ae': (0x1794E, 0x179D8),   # body of a redirected function
    'f_17b72e': (0x17B76, 0x17C08),   # body of a redirected function
    'f_17c08e': (0x17C0C, 0x17C54),   # body of a redirected function
    'f_17c54e': (0x17C58, 0x17EF0),   # body of a redirected function
    'f_ee40e': (0xEE44, 0xEECC),   # body of a redirected function
    'f_16fbce': (0x16FC0, 0x171A4),   # body of a redirected function
    'f_16faee': (0x16FB2, 0x16FBC),   # body of a redirected function
    'f_174e8e': (0x174EC, 0x174F2),   # body of a redirected function
    'f_17570e': (0x17574, 0x1757A),   # body of a redirected function
    'f_72cee': (0x72D2, 0x72EC),   # body of a redirected function
    'f_72ece': (0x72F0, 0x730E),   # body of a redirected function
    'f_6e22e': (0x6E26, 0x6E2E),   # body of a redirected function
    'f_724ce': (0x7250, 0x7258),   # body of a redirected function
    'f_bbee': (0xBC2, 0xBC8),   # body of a redirected function
    'f_b29ee': (0xB2A2, 0xB2E0),   # body of a redirected function
    'f_ab2ce': (0xAB30, 0xAB48),   # body of a redirected function
    'f_aaa0e': (0xAAA4, 0xAB2C),   # body of a redirected function
    'f_ab88e': (0xAB8C, 0xAC6E),   # body of a redirected function
    'f_ac6ee': (0xAC72, 0xAD2C),   # body of a redirected function
    'f_ad46e': (0xAD4A, 0xAE04),   # body of a redirected function
    'f_1482ee': (0x14832, 0x14924),   # body of a redirected function
    'f_746ee': (0x7472, 0x74B6),   # body of a redirected function
    'f_74b6e': (0x74BA, 0x757C),   # body of a redirected function
    'f_b318e': (0xB31C, 0xB508),   # body of a redirected function
    'f_a5ce': (0xA60, 0xA66),   # body of a redirected function
    'f_9b30e': (0x9B34, 0x9B58),   # body of a redirected function
    'f_9b58e': (0x9B5C, 0x9B9A),   # body of a redirected function
    'f_9b9ae': (0x9B9E, 0x9C34),   # body of a redirected function
    'f_1677ce': (0x16780, 0x1681C),   # body of a redirected function
    'f_1681ce': (0x16820, 0x16824),   # body of a redirected function
    'f_16824e': (0x16828, 0x16830),   # body of a redirected function
    'f_14026e': (0x1402A, 0x14264),   # body of a redirected function
    'f_14264e': (0x14268, 0x142F6),   # body of a redirected function
    'f_f380e': (0xF384, 0xF3EA),   # body of a redirected function
    'f_12376e': (0x1237A, 0x123AC),   # body of a redirected function
    'f_516ce': (0x5170, 0x5172),   # body of a redirected function
    'f_7258e': (0x725C, 0x72B2),   # body of a redirected function
    'f_72b2e': (0x72B6, 0x72C4),   # body of a redirected function
    'f_2aace': (0x2AB0, 0x2AF6),   # body of a redirected function
    'f_2af6e': (0x2AFA, 0x2B70),   # body of a redirected function
    'f_2bf8e': (0x2BFC, 0x2BFE),   # body of a redirected function
    'f_60ce': (0x610, 0x622),   # body of a redirected function
    'f_7c50e': (0x7C54, 0x7C5E),   # body of a redirected function
    'f_7cb6e': (0x7CBA, 0x7D18),   # body of a redirected function
    'f_4dae': (0x4DE, 0x55A),   # body of a redirected function
    'f_6e02e': (0x6E06, 0x6E22),   # body of a redirected function
    'f_54ace': (0x54B0, 0x54D4),   # body of a redirected function
    'f_6da0e': (0x6DA4, 0x6DC4),   # body of a redirected function
    'f_50a8e': (0x50AC, 0x513C),   # body of a redirected function
    'f_55ae': (0x55E, 0x5DE),   # body of a redirected function
    'f_660e': (0x664, 0x69E),   # body of a redirected function
    'f_5418e': (0x541C, 0x548C),   # body of a redirected function
    'f_111d8e': (0x111DC, 0x1123E),   # body of a redirected function
    'f_a9f6e': (0xA9FA, 0xAA2A),   # body of a redirected function
    'f_aa38e': (0xAA3C, 0xAAA0),   # body of a redirected function
    'f_b508e': (0xB50C, 0xB53A),   # body of a redirected function
    'f_b53ae': (0xB53E, 0xB576),   # body of a redirected function
    'f_8792e': (0x8796, 0x87D2),   # body of a redirected function
    'f_8ffce': (0x9000, 0x903C),   # body of a redirected function
    'f_fc86e': (0xFC8A, 0xFD00),   # body of a redirected function
    'f_10518e': (0x1051C, 0x105B0),   # body of a redirected function
    'f_fee8e': (0xFEEC, 0xFF94),   # body of a redirected function
    'f_16c24e': (0x16C28, 0x16C34),   # body of a redirected function
    'f_16c34e': (0x16C38, 0x16C3E),   # body of a redirected function
    'f_e7dce': (0xE7E0, 0xE7F6),   # body of a redirected function
    'f_e7f6e': (0xE7FA, 0xE810),   # body of a redirected function
    'f_80b0e': (0x80B4, 0x8110),      # body of a redirected function
    'f_fdbee': (0xFDC2, 0xFE26),      # body of a redirected function
    'f_14496e': (0x1449A, 0x144DC),      # body of a redirected function
    'f_f0a0e': (0xF0A4, 0xF0DE),      # body of a redirected function
    'f_14b52e': (0x14B56, 0x14B8E),      # body of a redirected function
    'f_b660e': (0xB664, 0xB69C),      # body of a redirected function
    'f_14a1ce': (0x14A20, 0x14A50),      # body of a redirected function
    'f_b058e': (0xB05C, 0xB07E),      # body of a redirected function
    'f_17474e': (0x17478, 0x17488),      # body of a redirected function
    'f_174bae': (0x174BE, 0x174C6),      # body of a redirected function
    'f_b736': (0xB736, 0xB758),      # BA stream table wrappers
    'f_cc34':  (0xCC34, 0xDD54),      # 0xCC34 0xCFBE 0xD0F6 0xD1A8 0xD1F6 0xD3A0 0xD8EE
                                      # 0xDA5A: helpers of the replaced 0xDD54/0x11F7E tree
    'f_10ee0': (0x10EE0, 0x10F38),    # stock 0x10EE0
    'f_12100': (0x12100, 0x1216A),    # stock 0x12100
    'f_12248': (0x12248, 0x122BC),    # stock 0x12248
    'f_c24a': (0xC24C, 0xC448),       # stock 0xC24A (pool 0xC448-0xC44F shared with live 0xC028/0xC142)
    'f_c450': (0xC450, 0xCAC8),       # rest of 0xC24A + 0xC5B6 + 0xC7E0 + 0xCA54
    'f_b99c': (0xB99C, 0xBF98),       # stock 0xB99C (its pool 0xBF98.. kept, harmless)
    'f_c028': (0xC028, 0xC142),       # stock 0xC028    # stock 0x105DC + 0x10658 (callers all in replaced code)
}
STEPS = {
    # validated 'orch' configuration, pll_relock moved into 0xDD54's space
    'orch_inplace': {
        'place': {'append': ['cau.S', 'rf_orch.S'], 'f_dd54': ['pll_relock.S']},
        'entries': CAU_ENTRIES,
        'calls': [(0xE2E2, 0x11F7E, 'rf_orch')],
        'dead': [0xDD54, 0x11F7E],
    },
    # + os/rf_leaf.S in 0x11F7E's space, rf_orch calling the leaves
    'leaf_inplace': {
        'place': {'append': ['cau.S', 'rf_orch_leaf.S'], 'f_dd54': ['pll_relock.S'],
                  'f_11f7e': ['rf_leaf.S']},
        'entries': CAU_ENTRIES,
        'calls': [(0xE2E2, 0x11F7E, 'rf_orch')],
        'dead': [0xDD54, 0x11F7E],
    },
    # + os/rf_leaf2.S (0x12228, 0x10E48, 0x10972, 0x122BC, 0xE7DC, 0xE578)
    'leaf2': {
        'place': {'append': ['cau.S', 'rf_orch_leaf.S', 'rf_leaf2.S'],
                  'f_dd54': ['pll_relock.S'], 'f_11f7e': ['rf_leaf.S']},
        'entries': CAU_ENTRIES,
        'calls': [(0xE2E2, 0x11F7E, 'rf_orch')],
        'dead': [0xDD54, 0x11F7E],
    },
    # + os/rf_pass.S rf_pass1 (stock 0xCAC8) in 0xCAC8's own space
    'pass1': {
        'place': {'append': ['cau.S', 'rf_orch_leaf.S', 'rf_leaf2.S'],
                  'f_dd54': ['pll_relock.S'], 'f_11f7e': ['rf_leaf.S'],
                  'f_cac8': ['rf_pass.S']},
        'entries': CAU_ENTRIES,
        'calls': [(0xE2E2, 0x11F7E, 'rf_orch')],
        'dead': [0xDD54, 0x11F7E, 0xCAC8],
    },
    # + os/rf_pass2.S (stock 0x11E5E) in 0x11E5E's own space
    'pass2': {
        'place': {'append': ['cau.S', 'rf_orch_leaf.S', 'rf_leaf2.S'],
                  'f_dd54': ['pll_relock.S'], 'f_cac8': ['rf_pass.S'],
                  'f_11e5e_11f7e': ['rf_leaf.S', 'rf_pass2.S']},
        'entries': CAU_ENTRIES,
        'calls': [(0xE2E2, 0x11F7E, 'rf_orch')],
        'dead': [0xDD54, 0x11F7E, 0xCAC8, 0x11E5E],
    },
    # + os/rf_chan.S (stock 0x10F38, SET_RF_CHANNEL radio sequence) in its own space
    'chan': {
        'place': {'append': ['cau.S', 'rf_orch_leaf.S', 'rf_chan.S'],
                  'f_dd54': ['pll_relock.S'], 'f_cac8': ['rf_pass.S'],
                  'f_11e5e_11f7e': ['rf_leaf.S', 'rf_pass2.S'],
                  'f_10f38b': ['rf_leaf2.S']},
        'entries': CAU_ENTRIES,
        'calls': [(0xE2E2, 0x11F7E, 'rf_orch'), (0x117EE, 0x10F38, 'rf_chan')],
        'dead': [0xDD54, 0x11F7E, 0xCAC8, 0x11E5E, 0x10F38],
    },
    # + os/rf_chsel.S (stock 0x10A10, channel -> center channel; emulator-equivalent)
    'chsel': {
        'place': {'append': ['cau.S', 'rf_orch_leaf.S', 'rf_chan.S'],
                  'f_dd54': ['pll_relock.S'], 'f_cac8': ['rf_pass.S'],
                  'f_11e5e_11f7e': ['rf_leaf.S', 'rf_pass2.S'],
                  'f_10f38b': ['rf_leaf2.S'], 'f_10a10': ['rf_chsel.S']},
        'entries': CAU_ENTRIES,
        'calls': [(0xE2E2, 0x11F7E, 'rf_orch'), (0x117EE, 0x10F38, 'rf_chan'),
                  (0x17D3C, 0x10A10, 'rf_chsel')],
        'dead': [0xDD54, 0x11F7E, 0xCAC8, 0x11E5E, 0x10F38, 0x10A10],
    },
    # + os/rf_rxcfg.S (0x105DC) and os/rf_bandcfg.S (0x10658), emulator-equivalent
    'rfcfg': {
        'place': {'append': ['cau.S', 'rf_orch_leaf.S', 'rf_chan.S'],
                  'f_dd54': ['pll_relock.S'], 'f_cac8': ['rf_pass.S'],
                  'f_11e5e_11f7e': ['rf_leaf.S', 'rf_pass2.S'],
                  'f_10f38b': ['rf_leaf2.S'], 'f_10a10': ['rf_chsel.S', 'rf_bandcfg.S'],
                  'f_105dc': ['rf_rxcfg.S']},
        'entries': CAU_ENTRIES,
        'calls': [(0xE2E2, 0x11F7E, 'rf_orch'), (0x117EE, 0x10F38, 'rf_chan'),
                  (0x17D3C, 0x10A10, 'rf_chsel'), (0x11AB6, 0x105DC, 'rf_rxcfg')],
        'dead': [0xDD54, 0x11F7E, 0xCAC8, 0x11E5E, 0x10F38, 0x10A10, 0x105DC, 0x10658],
    },
    # + os/rf_cau.c (0x10898 + 0x10772): first C module (Thumb-2, gcc -Os)
    'caus': {
        'place': {'append': ['cau.S', 'rf_orch_leaf.S', 'rf_chan.S'],
                  'f_dd54': ['pll_relock.S'], 'f_cac8': ['rf_pass.S'],
                  'f_11e5e_11f7e': ['rf_leaf.S', 'rf_pass2.S'],
                  'f_10f38b': ['rf_leaf2.S'], 'f_10a10': ['rf_chsel.S', 'rf_bandcfg.S'],
                  'f_105dc': ['rf_rxcfg.S'], 'f_10772': ['rf_cau.c']},
        'entries': CAU_ENTRIES,
        'calls': [(0xE2E2, 0x11F7E, 'rf_orch'), (0x117EE, 0x10F38, 'rf_chan'),
                  (0x17D3C, 0x10A10, 'rf_chsel'), (0x11AB6, 0x105DC, 'rf_rxcfg'),
                  (0x11AC4, 0x10898, 'rf_cau_sel')],
        'dead': [0xDD54, 0x11F7E, 0xCAC8, 0x11E5E, 0x10F38, 0x10A10, 0x105DC, 0x10658,
                 0x10772, 0x10898],
    },
    # + os/rf_chan2.c (0x10B9A PLL divider, 0x12248, 0x10D2A, 0x12100, 0x10DB6,
    #   0xDFF2, 0x10EE0), functions spread automatically over the free room
    'post': {
        'place': {'append': ['cau.S', 'rf_orch_leaf.S', 'rf_chan.S'],
                  'f_dd54': ['pll_relock.S'], 'f_cac8': ['rf_pass.S'],
                  'f_11e5e_11f7e': ['rf_leaf.S', 'rf_pass2.S'],
                  'f_10f38b': ['rf_leaf2.S'], 'f_10a10': ['rf_chsel.S', 'rf_bandcfg.S'],
                  'f_105dc': ['rf_rxcfg.S'], 'f_10772': ['rf_cau.c']},
        'auto': ['rf_chan2.c'],
        'free': ['f_10b9a', 'f_12248', 'f_12100', 'f_10ee0', 'f_10db6',
                 'f_10a10', 'f_105dc', 'f_10772', 'f_10f38b', 'append'],
        'entries': CAU_ENTRIES,
        'calls': [(0xE2E2, 0x11F7E, 'rf_orch'), (0x117EE, 0x10F38, 'rf_chan'),
                  (0x17D3C, 0x10A10, 'rf_chsel')],
        'dead': [0xDD54, 0x11F7E, 0xCAC8, 0x11E5E, 0x10F38, 0x10A10, 0x105DC, 0x10658,
                 0x10772, 0x10898, 0x11A8C, 0x10B9A, 0x10CF4, 0x10D2A, 0x10DB6,
                 0x10EE0, 0x12100, 0x12248, 0xDFF2],
    },
    # + os/rf_save.c (0xCA54, 0xC5B6, 0xC24A, 0xC7E0, 0xEF40): rf_pass1 is
    #   open-source down to a few stock calls; every module placed automatically
    'pass1x': {
        'place': {},
        'auto': ['cau.S', 'rf_orch_leaf.S', 'rf_chan.S', 'pll_relock.S', 'rf_pass.S',
                 'rf_leaf.S', 'rf_pass2.S', 'rf_leaf2.S', 'rf_chsel.S', 'rf_bandcfg.S',
                 'rf_rxcfg.S', 'rf_cau.c', 'rf_chan2.c', 'rf_save.c'],
        'free': ['f_c450', 'f_c24a', 'f_11e5e_11f7e', 'f_dd54', 'f_10772', 'f_10b9a',
                 'f_cac8', 'f_10a10', 'f_105dc', 'f_10f38b', 'f_12248', 'f_12100',
                 'f_10ee0', 'f_10db6', 'append'],
        'entries': CAU_ENTRIES,
        'calls': [(0xE2E2, 0x11F7E, 'rf_orch'), (0x117EE, 0x10F38, 'rf_chan'),
                  (0x17D3C, 0x10A10, 'rf_chsel'), (0x165E, 0xEF40, 'rf_dpd_tbl')],
        'dead': [0xDD54, 0x11F7E, 0xCAC8, 0x11E5E, 0x10F38, 0x10A10, 0x105DC, 0x10658,
                 0x10772, 0x10898, 0x11A8C, 0x10B9A, 0x10CF4, 0x10D2A, 0x10DB6,
                 0x10EE0, 0x12100, 0x12248, 0xDFF2, 0xC24A, 0xC5B6, 0xC7E0, 0xCA54,
                 0xCA56, 0xEF40, 0xEF42],
    },
    # + os/rf_cal.c (0xB99C gain search, 0xC028 cal loop, 0xBFA8 reset copy)
    'cal': {
        'place': {},
        'auto': ['cau.S', 'rf_orch_leaf.S', 'rf_chan.S', 'pll_relock.S', 'rf_pass.S',
                 'rf_leaf.S', 'rf_pass2.S', 'rf_leaf2.S', 'rf_chsel.S', 'rf_bandcfg.S',
                 'rf_rxcfg.S', 'rf_cau.c', 'rf_chan2.c', 'rf_txpwr.c', 'libc.c', 'rf_save.c', 'rf_cal.c'],
        'free': ['f_b99c', 'f_c450', 'f_c24a', 'f_11e5e_11f7e', 'f_dd54', 'f_10772',
                 'f_10b9a', 'f_c028', 'f_cac8', 'f_10a10', 'f_105dc', 'f_10f38b',
                 'f_12248', 'f_12100', 'f_10ee0', 'f_10db6', 'append'],
        'entries': CAU_ENTRIES,
        'calls': [(0xE2E2, 0x11F7E, 'rf_orch'), (0x117EE, 0x10F38, 'rf_chan'),
                  (0x17D3C, 0x10A10, 'rf_chsel'), (0x165E, 0xEF40, 'rf_dpd_tbl')],
        'dead': [0xDD54, 0x11F7E, 0xCAC8, 0x11E5E, 0x10F38, 0x10A10, 0x105DC, 0x10658,
                 0x10772, 0x10898, 0x11A8C, 0x10B9A, 0x10CF4, 0x10D2A, 0x10DB6,
                 0x10EE0, 0x12100, 0x12248, 0xDFF2, 0xC24A, 0xC5B6, 0xC7E0, 0xCA54,
                 0xCA56, 0xEF40, 0xEF42, 0xB99C, 0xC028],
    },
    # + os/rf_misc.c: 9 remaining stock helpers of the radio tree (0x18028 still stock)
    'misc': {
        'place': {},
        'auto': ['cau.S', 'rf_orch_leaf.S', 'rf_chan.S', 'pll_relock.S', 'rf_pass.S',
                 'rf_leaf.S', 'rf_pass2.S', 'rf_leaf2.S', 'rf_chsel.S', 'rf_bandcfg.S',
                 'rf_rxcfg.S', 'rf_cau.c', 'rf_chan2.c', 'rf_txpwr.c', 'libc.c', 'rf_save.c', 'rf_cal.c', 'rf_misc.c'],
        'free': ['f_b99c', 'f_c450', 'f_c24a', 'f_11e5e_11f7e', 'f_dd54', 'f_10772',
                 'f_10b9a', 'f_c028', 'f_cac8', 'f_10a10', 'f_105dc', 'f_10f38b',
                 'f_12248', 'f_12100', 'f_10ee0', 'f_10db6', 'append'],
        'entries': CAU_ENTRIES,
        'calls': [(0xE2E2, 0x11F7E, 'rf_orch'), (0x117EE, 0x10F38, 'rf_chan'),
                  (0x17D3C, 0x10A10, 'rf_chsel'), (0x165E, 0xEF40, 'rf_dpd_tbl')],
        'dead': [0xDD54, 0x11F7E, 0xCAC8, 0x11E5E, 0x10F38, 0x10A10, 0x105DC, 0x10658,
                 0x10772, 0x10898, 0x11A8C, 0x10B9A, 0x10CF4, 0x10D2A, 0x10DB6,
                 0x10EE0, 0x12100, 0x12248, 0xDFF2, 0xC24A, 0xC5B6, 0xC7E0, 0xCA54,
                 0xCA56, 0xEF40, 0xEF42, 0xB99C, 0xC028],
    },
    # test: misc + snapshot of st/globals at rf_orch entry (for the jbs0 graft)
    'snap': {
        'place': {},
        'auto': ['cau.S', 'rf_orch_leaf.S', 'rf_chan.S', 'pll_relock.S', 'rf_pass.S',
                 'rf_leaf.S', 'rf_pass2.S', 'rf_leaf2.S', 'rf_chsel.S', 'rf_bandcfg.S',
                 'rf_rxcfg.S', 'rf_cau.c', 'rf_chan2.c', 'rf_txpwr.c', 'libc.c', 'rf_save.c', 'rf_cal.c', 'rf_misc.c', 'snap.c', 'statedump.c'],
        'free': ['f_b99c', 'f_c450', 'f_c24a', 'f_11e5e_11f7e', 'f_dd54', 'f_10772',
                 'f_10b9a', 'f_c028', 'f_cac8', 'f_10a10', 'f_105dc', 'f_10f38b',
                 'f_12248', 'f_12100', 'f_10ee0', 'f_10db6', 'append'],
        'entries': CAU_ENTRIES,
        'calls': [(0xE2E2, 0x11F7E, 'rf_orch_snap'), (0x117EE, 0x10F38, 'rf_chan'),
                  (0x17D3C, 0x10A10, 'rf_chsel'), (0x165E, 0xEF40, 'rf_dpd_tbl')],
        'dead': [0xDD54, 0x11F7E, 0xCAC8, 0x11E5E, 0x10F38, 0x10A10, 0x105DC, 0x10658,
                 0x10772, 0x10898, 0x11A8C, 0x10B9A, 0x10CF4, 0x10D2A, 0x10DB6,
                 0x10EE0, 0x12100, 0x12248, 0xDFF2, 0xC24A, 0xC5B6, 0xC7E0, 0xCA54,
                 0xCA56, 0xEF40, 0xEF42, 0xB99C, 0xC028],
    },
    # misc + the boot steps of 0xE292 open-source (CAU serial init, mode-4 and
    # dual tables, calibration upload, MAC/baseband bring-up)
    'boot': {
        'place': {},
        'auto': ['cau.S', 'rf_orch_leaf.S', 'rf_chan.S', 'pll_relock.S', 'rf_pass.S',
                 'rf_leaf.S', 'rf_pass2.S', 'rf_leaf2.S', 'rf_chsel.S', 'rf_bandcfg.S',
                 'rf_rxcfg.S', 'rf_cau.c', 'rf_chan2.c', 'rf_txpwr.c', 'libc.c', 'rf_save.c', 'rf_cal.c', 'rf_misc.c',
                 'cau_init.c', 'rf_boot.c', 'mac_init.c', 'boot_diag.c'],
        'free': ['f_b99c', 'f_c450', 'f_c24a', 'f_11e5e_11f7e', 'f_dd54', 'f_10772',
                 'f_10b9a', 'f_c028', 'f_cac8', 'f_10a10', 'f_105dc', 'f_10f38b',
                 'f_12248', 'f_12100', 'f_10ee0', 'f_10db6', 'f_e988', 'f_11b1a',
                 'f_11964', 'f_f500', 'f_e810', 'f_f4ca', 'f_104a0', 'f_16456',
                 'f_11dfc', 'f_cc34', 'append'],
        'entries': CAU_ENTRIES,
        'calls': [(0xE2E2, 0x11F7E, 'rf_orch'), (0x117EE, 0x10F38, 'rf_chan'),
                  (0x17D3C, 0x10A10, 'rf_chsel'), (0x165E, 0xEF40, 'rf_dpd_tbl'),
                  (0xE2B4, 0xE988, 'cau_serial_init'), (0xE2C8, 0x11B1A, 'rf_boot_regs'),
                  (0xE2CC, 0x11B48, 'rf_boot_dual'), (0xE2D0, 0x11964, 'rf_cal_upload_rec'),
                  (0xE2D6, 0xF500, 'mac_init')],
        'dead': [0xDD54, 0x11F7E, 0xCAC8, 0x11E5E, 0x10F38, 0x10A10, 0x105DC, 0x10658,
                 0x10772, 0x10898, 0x11A8C, 0x10B9A, 0x10CF4, 0x10D2A, 0x10DB6,
                 0x10EE0, 0x12100, 0x12248, 0xDFF2, 0xC24A, 0xC5B6, 0xC7E0, 0xCA54,
                 0xCA56, 0xEF40, 0xEF42, 0xB99C, 0xC028,
                 0xE988, 0x11B1A, 0x11B48, 0x11964, 0xF500, 0xE810, 0xF4CA, 0x104A0,
                 0x97B2, 0x164EA, 0x16456, 0x16478, 0x11DFC,
                 0xCC34, 0xCFBE, 0xD0F6, 0xD1A8, 0xD1F6, 0xD3A0, 0xD8EE, 0xDA5A],
    },
    # test: boot + snapshot/state dump at rf_orch entry (stock side of the graft diff)
    'snapb': None,
    # test: misc + CAU probe after every step of stock 0xE292 (jbs0 graft diagnosis)
    'pfxprobe': {
        'place': {'append': ['pfxprobe.c']},
        'auto': ['cau.S', 'rf_orch_leaf.S', 'rf_chan.S', 'pll_relock.S', 'rf_pass.S',
                 'rf_leaf.S', 'rf_pass2.S', 'rf_leaf2.S', 'rf_chsel.S', 'rf_bandcfg.S',
                 'rf_rxcfg.S', 'rf_cau.c', 'rf_chan2.c', 'rf_txpwr.c', 'libc.c', 'rf_save.c', 'rf_cal.c', 'rf_misc.c'],
        'free': ['f_b99c', 'f_c450', 'f_c24a', 'f_11e5e_11f7e', 'f_dd54', 'f_10772',
                 'f_10b9a', 'f_c028', 'f_cac8', 'f_10a10', 'f_105dc', 'f_10f38b',
                 'f_12248', 'f_12100', 'f_10ee0', 'f_10db6', 'f_e292', 'append'],
        'entries': CAU_ENTRIES,
        'calls': [(0x56E, 0xE292, 'pfx_probe'), (0x117EE, 0x10F38, 'rf_chan'),
                  (0x17D3C, 0x10A10, 'rf_chsel'), (0x165E, 0xEF40, 'rf_dpd_tbl')],
        'dead': [0xDD54, 0x11F7E, 0xCAC8, 0x11E5E, 0x10F38, 0x10A10, 0x105DC, 0x10658,
                 0x10772, 0x10898, 0x11A8C, 0x10B9A, 0x10CF4, 0x10D2A, 0x10DB6,
                 0x10EE0, 0x12100, 0x12248, 0xDFF2, 0xC24A, 0xC5B6, 0xC7E0, 0xCA54,
                 0xCA56, 0xEF40, 0xEF42, 0xB99C, 0xC028, 0xE292],
    },
}

# boot + the whole 0xE292 sequence open-source (radio_boot); 0x17B48 still stock
STEPS['radio'] = dict(
    STEPS['boot'],
    auto=STEPS['boot']['auto'][:-1] + ['radio_boot.c'],
    free=STEPS['boot']['free'][:-1] + ['f_e1be', 'f_11e2a', 'f_171a4', 'f_16c64', 'f_124dc',
                                       'f_ef94', 'f_12dd0', 'f_18028', 'f_18028b', 'f_17a1c', 'append'],
    calls=[(0x56E, 0xE292, 'radio_boot')] + STEPS['boot']['calls'][1:4],
    dead=STEPS['boot']['dead'] + [0xE292, 0xE1BE, 0x11E2A, 0xE274, 0x171A4, 0x16C64, 0x124DC,
                                  0x124E0, 0xEF94, 0xE286, 0x12DD0, 0x18028, 0x17A1C, 0x17A1E])

# radio + the board data parser 0x17B48/0x15F38 open-source
STEPS['board'] = dict(
    STEPS['radio'],
    auto=STEPS['radio']['auto'] + ['board_tbl.c', 'board_src.c', 'board_rec.c', 'board_parse.c'],
    free=STEPS['radio']['free'][:-1] + ['f_14baa', 'f_15f38', 'append'],
    dead=STEPS['radio']['dead'] + [0x17B48, 0x14A82] + [0x14BAA, 0x14DCA, 0x14F6A, 0x1509C, 0x150FC, 0x15158, 0x15220, 0x15536, 0x15808, 0x1589A, 0x1591A, 0x159A2, 0x15A28, 0x15A8C, 0x15B38, 0x15BDC, 0x15C82, 0x15DCA, 0x15DD2, 0x15E9C, 0x15F38, 0x16048, 0x1604C, 0x16084])

# board + MAC/host-interface register helpers (entry redirects)
MACREG_ENTRIES = [
    (0x124D8, 'hif_two'),
    (0x124B2, 'hif_c10_get'),
    (0x124BA, 'hif_c2c_set'),
    (0x808E, 'mq_reset'),
    (0x8098, 'mq_pop'),
    (0xEECC, 'dpd_tbl_init'),
    (0xFBF6, 'mac_a0_set'),
    (0xFC0E, 'mac_a4_set'),
    (0xFC26, 'mac_260_set'),
    (0x1643E, 'mac_e30_set'),
    (0xF418, 'mac_radio_en'),
    (0xF78C, 'mac_300_b2'),
    (0xFDA4, 'mac_2d4_b1'),
    (0xFD88, 'mac_644_set'),
    (0x10028, 'mac_380_count'),
    (0x105B0, 'rf_rd'),
    (0x105BA, 'rf_wr'),
]
STEPS['macreg'] = dict(STEPS['board'], auto=STEPS['board']['auto'] + ['mac_reg.c'],
                       entries=CAU_ENTRIES + MACREG_ENTRIES)
if os.environ.get('MACREG_ONLY') is not None:    # bisection: redirect only these helpers
    _only = os.environ['MACREG_ONLY'].split(',')
    STEPS['macregx'] = dict(STEPS['macreg'],
                            entries=CAU_ENTRIES + [e for e in MACREG_ENTRIES if e[1] in _only])

# macreg + the host command dispatcher (ported commands; the rest falls back
# to the stock dispatcher)
STEPS['hcmd'] = dict(STEPS['macreg'], auto=STEPS['macreg']['auto'] + ['hostcmd.c'],
                     free=STEPS['macreg']['free'][:-1] + ['f_1062', 'f_b758', 'f_dff2', 'f_e394', 'f_e3ae', 'f_e3c8', 'f_e434', 'f_e498', 'f_175e6', 'f_1778e', 'f_178ba', 'f_14a60', 'append'],
                     dead=STEPS['macreg']['dead'] + [0x1062, 0xB758, 0xDFF2, 0xE042, 0xE052, 0xE0AA, 0xE578, 0xE594, 0x14A60, 0x14A82, 0x14ADE, 0x175E6, 0x175EE, 0x1765E, 0x1778E, 0x178BA],
                     calls=STEPS['macreg']['calls'] + [(0x2B4A, 0x1062, 'hc_dispatch')])

STEPS['ba'] = dict(STEPS['hcmd'], auto=STEPS['hcmd']['auto'] + ['ba.c'],
                   free=STEPS['hcmd']['free'][:-1] + ['f_c28', 'f_1444e', 'f_144dc', 'append'],
                   dead=STEPS['hcmd']['dead'] + [0xC28, 0x1444E, 0x144DC, 0x1458E, 0x14590, 0x1461E, 0x14698])

LEAF1 = ['f_7638', 'f_860e', 'f_97c0', 'f_9a88', 'f_b00a', 'f_b07e', 'f_b6a2', 'f_135b2', 'f_14956']
STEPS['leaf1'] = dict(STEPS['ba'], auto=STEPS['ba']['auto'] + ['bss.c', 'key.c', 'sta.c', 'txq.c', 'rate.c'],
                      free=STEPS['ba']['free'][:-1] + LEAF1 + ['append'],
                      dead=STEPS['ba']['dead'] + [0x7638, 0x766E, 0x860E, 0x97C0, 0x9A88, 0xB00A,
                                                  0xB07E, 0xB09A, 0xB6A2, 0x135B2, 0x14956])

LEAF2 = ['f_7d8a', 'f_7fea', 'f_82c8', 'f_8756', 'f_8c6c', 'f_f764', 'f_fc6c', 'f_fd74', 'f_f4e8', 'f_164d8', 'f_13204', 'f_5162', 'f_bac', 'f_10262', 'f_1216a', 'f_1072a', 'f_105c2']
STEPS['leaf2'] = dict(STEPS['leaf1'], auto=STEPS['leaf1']['auto'] + ['statbl.c', 'macmisc.c'],
                      free=STEPS['leaf1']['free'][:-1] + LEAF2 + ['append'],
                      dead=STEPS['leaf1']['dead'] + [0x7D8A, 0x7FEA, 0x82C8, 0x830E, 0x8368, 0x8756, 0x876C, 0x8C6C, 0x8C84, 0x8E42, 0x8E80, 0xF764, 0xFC6C, 0xFD74, 0xFD80, 0xF4E8, 0x164D8, 0x13204, 0x5162, 0xBAC, 0x10262, 0x1216A, 0x1072A, 0x105C2])

LEAF3 = ['f_1619c', 'f_16116', 'f_99a4', 'f_7e52', 'f_87d2', 'f_10174b', 'f_fd00', 'f_f7a6', 'f_f71a', 'f_7f40', 'f_ed34', 'f_f432', 'f_7b66', 'f_7bfe']
STEPS['leaf3'] = dict(STEPS['leaf2'], auto=STEPS['leaf2']['auto'] + ['cam.c'],
                      free=STEPS['leaf2']['free'][:-1] + LEAF3 + ['append'],
                      dead=STEPS['leaf2']['dead'] + [0x1619C, 0x162D8, 0x16116, 0x99A4, 0x7E52, 0x87D2, 0x10174, 0x1019A, 0x101DE, 0xFD00, 0xF7A6, 0xF71A, 0x7F40, 0xED34, 0xF432, 0x7B66, 0x7BFE])

LEAF4 = ['f_10070', 'f_fe74', 'f_ff94', 'f_16488', 'f_16526', 'f_1233c', 'f_ad42']
STEPS['leaf4'] = dict(STEPS['leaf3'], free=STEPS['leaf3']['free'][:-1] + LEAF4 + ['append'],
                      dead=STEPS['leaf3']['dead'] + [0x10070, 0xFE74, 0xFF94, 0x16488, 0x16526, 0x1233C, 0x1235E, 0xAD42])

STEPS['leaf4c'] = dict(STEPS['leaf3'])          # bisection: leaf4 code, leaf3 regions
for _t in filter(None, os.environ.get('OS_TRIM', '').split(',')):   # bisection: shorten region ends
    _k, _n = _t.split(':')
    REGIONS[_k] = (REGIONS[_k][0], REGIONS[_k][1] - int(_n))

LEAF5_ENTRIES = [
    (0x14496, 'ba_win'),
    (0xF0A0, 'ba_tbl_wr'),
    (0x14B52, 'pwr_band_idx'),
    (0xB660, 'rt_ant_mask'),
    (0x14A1C, 'ch_freq'),
    (0xB058, 'rt_code'),
    (0xB65A, 'rt_ant'),
    (0x17474, 'bdt_a0_get'),
    (0x174BA, 'bdt_l1_get'),
    (0x1749C, 'bdt_w1_get'),
    (0x1744E, 'bdt_w0_get'),
    (0x17416, 'bdt_b0_get'),
]
STEPS['leaf5'] = dict(STEPS['leaf4'], entries=STEPS['leaf4']['entries'] + LEAF5_ENTRIES,
                      free=STEPS['leaf4']['free'][:-1] + ['f_14496e', 'f_f0a0e', 'f_14b52e', 'f_b660e', 'f_14a1ce', 'f_b058e', 'f_17474e', 'f_174bae'] + ['append'])

LEAF6_ENTRIES = [
    (0xEA38, 'rt_leg_cls'),
    (0xEA54, 'rt_ht_cls'),
    (0xEA92, 'rt_vht_cls'),
    (0x80B0, 'sta_ht_mode'),
    (0xFDBE, 'bss_minmax'),
    (0xFE2C, 'bss_bcn_trim'),
]
STEPS['leaf6'] = dict(STEPS['leaf5'], entries=STEPS['leaf5']['entries'] + LEAF6_ENTRIES,
                      free=STEPS['leaf5']['free'][:-1] + ['f_ea38e', 'f_ea54e', 'f_ea92e', 'f_80b0e', 'f_fdbee'] + ['append'])

LEAF7_ENTRIES = [
    (0x1320E, 'rt_kbps'),
    (0x10296, 'mac_cw_init'),
    (0x1036C, 'mac_3set'),
    (0xF1F8, 'mac_pre_timing'),
]
STEPS['leaf7'] = dict(STEPS['leaf6'], entries=STEPS['leaf6']['entries'] + LEAF7_ENTRIES,
                      free=STEPS['leaf6']['free'][:-1] + ['f_1320ee', 'f_10296e', 'f_f1f8e'] + ['append'])

# leaf8: BA stream table wrappers 0xB736/0xB746 inlined into hostcmd (BA_TBL) and freed
STEPS['leaf8'] = dict(STEPS['leaf7'], free=STEPS['leaf7']['free'][:-1] + ['f_b736', 'append'],
                      dead=STEPS['leaf7']['dead'] + [0xB736, 0xB746])

# leaf9: tx power table 0xEAFA (+ getters 0xECB6/0xECD2, entry-redirected), os/txpwr_tbl.c
STEPS['leaf9'] = dict(STEPS['leaf8'], auto=STEPS['leaf8']['auto'] + ['txpwr_tbl.c'],
                      entries=STEPS['leaf8']['entries'] + [(0xECB6, 'pwr_tbl_get'),
                                                           (0xECD2, 'pwr_tbl_for')],
                      free=STEPS['leaf8']['free'][:-1] + ['f_eafa', 'f_ecb6e', 'f_ecd2e', 'append'],
                      dead=STEPS['leaf8']['dead'] + [0xEAFA])

# leaf10: CAU calibration slots 0xED68/0xEEE4 (os/cau_chain.c), DFS pulse width / PRI
# match 0x16830/0x16908 (os/dfs.c) - entry-redirected
STEPS['leaf10'] = dict(STEPS['leaf9'], auto=STEPS['leaf9']['auto'] + ['cau_chain.c', 'dfs.c'],
                       entries=STEPS['leaf9']['entries'] + [
                           (0xED68, 'cau_slot_set'), (0xEEE4, 'cau_slot_add'),
                           (0x16830, 'dfs_width_class'), (0x16908, 'dfs_pri_match')],
                       free=STEPS['leaf9']['free'][:-1] + ['f_ed68e', 'f_eee4e', 'f_16830e', 'f_16908e',
                                                           'append'])

# leaf11: host DMA cipher engine - encrypt 0x1293C, decrypt 0x129B2, CCMP tx 0x12A4C
# (os/crypto_hw.c), entry-redirected
STEPS['leaf11'] = dict(STEPS['leaf10'], auto=STEPS['leaf10']['auto'] + ['crypto_hw.c'],
                       entries=STEPS['leaf10']['entries'] + [
                           (0x1293C, 'hwc_wep_tx'), (0x129B2, 'hwc_wep_rx'),
                           (0x12A4C, 'hwc_tkip_tx')],
                       free=STEPS['leaf10']['free'][:-1] + ['f_1293ce', 'f_129b2e', 'f_12a4ce', 'append'])

# leaf12: CCMP receive 0x12B62 (os/crypto_hw.c), rate mode / table init / A-MPDU limit
# 0x9D38 / 0x9D94 / 0x9EBA (os/rate_lim.c) - entry-redirected
STEPS['leaf12'] = dict(STEPS['leaf11'], auto=STEPS['leaf11']['auto'] + ['rate_lim.c'],
                       entries=STEPS['leaf11']['entries'] + [
                           (0x12B62, 'hwc_tkip_rx'), (0x9D38, 'rt_mode'),
                           (0x9D94, 'rt_tbl_init'), (0x9EBA, 'rt_limit')],
                       free=STEPS['leaf11']['free'][:-1] + ['f_12b62e', 'f_9d38e', 'f_9d94e', 'f_9ebae',
                                                           'append'])

# leaf13: station slot match 0x13F36, rate table kbps 0x1349E, BA rx dispatch 0xB5D4
# (os/ba_slot.c) - entry-redirected
STEPS['leaf13'] = dict(STEPS['leaf12'], auto=STEPS['leaf12']['auto'] + ['ba_slot.c'],
                       entries=STEPS['leaf12']['entries'] + [
                           (0x13F36, 'sta_slot_match'), (0x1349E, 'rt_rate_kbps'),
                           (0xB5D4, 'ba_rx_frame')],
                       free=STEPS['leaf12']['free'][:-1] + ['f_13f36e', 'f_1349ee', 'f_b5d4e', 'append'])

# leaf14: DFS domain classify 0x16B8C, MAC timer set 0x10376, rate word 0xF278
# (os/dfs_classify.c) - entry-redirected
STEPS['leaf14'] = dict(STEPS['leaf13'], auto=STEPS['leaf13']['auto'] + ['dfs_classify.c'],
                       entries=STEPS['leaf13']['entries'] + [
                           (0x16B8C, 'dfs_classify'), (0x10376, 'mq_timer_set'),
                           (0xF278, 'rt_word')],
                       free=STEPS['leaf13']['free'][:-1] + ['f_16b8ce', 'f_10376e', 'f_f278e', 'append'])

# leaf15: host DMA rings - reclaim 0x63C2, fill 0x56DE; peer table init 0x7C5E
# (os/ring.c) - entry-redirected
STEPS['leaf15'] = dict(STEPS['leaf14'], auto=STEPS['leaf14']['auto'] + ['ring.c'],
                       entries=STEPS['leaf14']['entries'] + [
                           (0x63C2, 'ring_reclaim'), (0x56DE, 'ring_fill'),
                           (0x7C5E, 'peer_tbl_init')],
                       free=STEPS['leaf14']['free'][:-1] + ['f_63c2e', 'f_56dee', 'f_7c5ee', 'append'])

def _l14(ent, regs):                              # bisection of leaf14
    return dict(STEPS['leaf13'], auto=STEPS['leaf13']['auto'] + ['dfs_classify.c'],
                entries=STEPS['leaf13']['entries'] + [ent],
                free=STEPS['leaf13']['free'][:-1] + regs + ['append'])
STEPS['leaf14a'] = _l14((0x16B8C, 'dfs_classify'), ['f_16b8ce'])
STEPS['leaf14b'] = _l14((0x10376, 'mq_timer_set'), ['f_10376e'])
STEPS['leaf14c'] = _l14((0xF278, 'rt_word'), ['f_f278e'])

def _l15(ent, regs):                              # bisection of leaf15
    return dict(STEPS['leaf14'], auto=STEPS['leaf14']['auto'] + ['ring.c'],
                entries=STEPS['leaf14']['entries'] + [ent],
                free=STEPS['leaf14']['free'][:-1] + regs + ['append'])
STEPS['leaf15a'] = _l15((0x63C2, 'ring_reclaim'), ['f_63c2e'])
STEPS['leaf15b'] = _l15((0x56DE, 'ring_fill'), ['f_56dee'])
STEPS['leaf15c'] = _l15((0x7C5E, 'peer_tbl_init'), ['f_7c5ee'])
STEPS['leaf15ac'] = dict(_l15((0x63C2, 'ring_reclaim'), ['f_63c2e', 'f_7c5ee']),
                         entries=STEPS['leaf14']['entries'] + [(0x63C2, 'ring_reclaim'),
                                                               (0x7C5E, 'peer_tbl_init')])

# leaf16: interrupt save/restore 0x868 / 0x88C entry-redirected to the open versions
# (os/board_src.c, equivalent since step board) - unblocks most of the remaining runtime
STEPS['leaf16'] = dict(STEPS['leaf15'], entries=STEPS['leaf15']['entries'] + [
                           (0x868, 'irq_save'), (0x88C, 'irq_restore')],
                       free=STEPS['leaf15']['free'][:-1] + ['f_868e', 'f_88ce', 'append'])

# leaf17: ROM kernel wrappers - byte pool init 0x77A, queue send 0x8B4 / receive 0x934
# (os/rtos.c) - entry-redirected
STEPS['leaf17'] = dict(STEPS['leaf16'], auto=STEPS['leaf16']['auto'] + ['rtos.c'],
                       entries=STEPS['leaf16']['entries'] + [
                           (0x77A, 'rtos_bytepool_init'), (0x8B4, 'rtos_q_send'),
                           (0x934, 'rtos_q_recv')],
                       free=STEPS['leaf16']['free'][:-1] + ['f_77ae', 'f_8b4e', 'f_934e', 'append'])

# leaf18: MAC / SQRAM hardware message queues 0xF9BC/0xF9FA/0xFA2C/0xFA6E (os/hwq.c)
STEPS['leaf18'] = dict(STEPS['leaf17'], auto=STEPS['leaf17']['auto'] + ['hwq.c'],
                       entries=STEPS['leaf17']['entries'] + [
                           (0xF9BC, 'sq_peek'), (0xF9FA, 'hwq_full'),
                           (0xFA2C, 'hwq_peek'), (0xFA6E, 'hwq_push')],
                       free=STEPS['leaf17']['free'][:-1] + ['f_f9bce', 'f_f9fae', 'f_fa2ce', 'f_fa6ee',
                                                           'append'])

# leaf19: host DMA channel config / enable 0x12530 / 0x12586
# (os/dmach.c) - entry-redirected
STEPS['leaf19'] = dict(STEPS['leaf18'], auto=STEPS['leaf18']['auto'] + ['dmach.c'],
                       entries=STEPS['leaf18']['entries'] + [
                           (0x12530, 'dma_ch_cfg'), (0x12586, 'dma_ch_en')],
                       free=STEPS['leaf18']['free'][:-1] + ['f_12530e', 'f_12586e', 'append'])
# (msg_pool_init 0x731C is ported but does not fit the holes yet)

# leaf20: reclaim the stock code made unreachable by earlier steps but never freed
# (os_inventory OS_UNUSED minus the freed regions): room for the next ports, no new code.
# Only regions every static branch into which comes from freed code are kept: 23 were
# entered from "(root)" functions the inventory deems dead but that run (0x118F8 from
# 0x11AD2: putting code there hung the boot, leaf22).
RECL = ['r_8cc', 'r_95a', 'r_bc8', 'r_be8', 'r_c08', 'r_97b2', 'r_9d4c', 'r_9ea0', 'r_b5f4', 'r_bfa8', 'r_c448', 'r_cbf6', 'r_e844', 'r_e8b0', 'r_ee0a', 'r_f78c', 'r_fd88', 'r_fda4', 'r_1036c', 'r_10e48', 'r_10ea8', 'r_10ec8', 'r_118de', 'r_12182', 'r_121a6', 'r_122bc', 'r_124b2', 'r_14b2c', 'r_14b44', 'r_163de', 'r_16c18', 'r_1729e', 'r_172cc', 'r_172fa', 'r_17356', 'r_1737e', 'r_173ac', 'r_1740e', 'r_1741e', 'r_17426', 'r_1743a', 'r_17444', 'r_17458', 'r_17460', 'r_17488', 'r_17492', 'r_174a6', 'r_174ae', 'r_174c6', 'r_174d0', 'r_174e8', 'r_174f2', 'r_17570', 'r_1757a', 'r_17a5e', 'r_17b48']
STEPS['leaf20'] = dict(STEPS['leaf19'], free=STEPS['leaf19']['free'][:-1] + RECL + ['append'],
                       dead=STEPS['leaf19']['dead'] + [3016, 3048, 3080, 38834, 49064, 49738, 52214, 59460, 59568, 59694, 59876, 60696, 67328, 67350, 67394, 69092, 69192, 69288, 69320, 69432, 71902, 71928, 74114, 74150, 74428, 84780, 84804, 91102, 91132, 94878, 94924, 94970, 95010, 95062, 95102, 95148, 95246, 95262, 95270, 95290, 95300, 95320, 95328, 95368, 95378, 95398, 95406, 95430, 95440, 95464, 95474, 95536, 95600, 95610, 96862, 97096])

# leaf21: host DMA ring descriptors init 0x54E0 (os/ringinit.c), message pool init 0x731C
# (os/msgpool.c) - entry-redirected, in the room reclaimed by leaf20
STEPS['leaf21'] = dict(STEPS['leaf20'], auto=STEPS['leaf20']['auto'] + ['ringinit.c', 'msgpool.c'],
                       entries=STEPS['leaf20']['entries'] + [
                           (0x54E0, 'ring_init'), (0x731C, 'msg_pool_init')],
                       free=STEPS['leaf20']['free'][:-1] + ['f_54e0e', 'f_731ce', 'append'])

# leaf22: ROM kernel timer register / start 0xA66 / 0xAAE (os/rtos2.c) - entry-redirected
STEPS['leaf22'] = dict(STEPS['leaf21'], auto=STEPS['leaf21']['auto'] + ['rtos2.c'],
                       entries=STEPS['leaf21']['entries'] + [
                           (0xA66, 'rtos_timer_register'), (0xAAE, 'rtos_timer_start')],
                       free=STEPS['leaf21']['free'][:-1] + ['f_a66e', 'f_aaee', 'append2', 'append'])
# (0x622 / 0x69E ported in os/rtos3.c: hung the boot when placed in a bad reclaimed region)

# leaf23: peer queue unlink 0x7F7A, rate capability 0x1302C, management rate word 0xF2D4
# (os/rate_word.c), event register 0x622 / thread create 0x69E (os/rtos3.c)
STEPS['leaf23'] = dict(STEPS['leaf22'], auto=STEPS['leaf22']['auto'] + ['rate_word.c', 'rtos3.c'],
                       entries=STEPS['leaf22']['entries'] + [
                           (0x7F7A, 'peer_q_unlink'), (0x1302C, 'rt_cap_ok'),
                           (0xF2D4, 'rt_mgmt_word'), (0x622, 'rtos_ev_register'),
                           (0x69E, 'rtos_thread_create')],
                       free=STEPS['leaf22']['free'][:-2] + ['f_7f7ae', 'f_1302ce', 'f_f2d4e', 'f_622e',
                                                           'f_69ee', 'append2', 'append'])

# leaf24: 14-entry rate table init 0x13100, per-BSS management rate 0xB136 (os/ratetbl.c)
STEPS['leaf24'] = dict(STEPS['leaf23'], auto=STEPS['leaf23']['auto'] + ['ratetbl.c'],
                       entries=STEPS['leaf23']['entries'] + [
                           (0x13100, 'rt_tbl14_init'), (0xB136, 'bss_mgmt_rate')],
                       free=STEPS['leaf23']['free'][:-2] + ['f_13100e', 'f_b136e', 'append2', 'append'])

# leaf25: IE builders 0x7820 / 0x7862, sub-block 0x78A8, board-data accessors
# 0x17F1E / 0x17F52 / 0x17F8A / 0x17FBC (os/board_get.c)
STEPS['leaf25'] = dict(STEPS['leaf24'], auto=STEPS['leaf24']['auto'] + ['board_get.c'],
                       entries=STEPS['leaf24']['entries'] + [
                           (0x7820, 'wep_key_group'), (0x7862, 'wep_key_slot'),
                           (0x78A8, 'ccmp_key_of'), (0x17F1E, 'bd_w0'),
                           (0x17F52, 'bd_a0'), (0x17F8A, 'bd_w1'),
                           (0x17FBC, 'bd_b0_bits')],
                       free=STEPS['leaf24']['free'][:-2] + ['f_7820e', 'f_7862e', 'f_78a8e', 'f_17f1ee',
                                                           'f_17f52e', 'f_17f8ae', 'f_17fbce', 'append2',
                                                           'append'])

# leaf26: board TX power load 0x16E48, tick count 0xAE92, indirect MAC read 0xF14E, frame
# rate descriptor 0x3BAA (os/pwr_load.c)
STEPS['leaf26'] = dict(STEPS['leaf25'], auto=STEPS['leaf25']['auto'] + ['pwr_load.c'],
                       entries=STEPS['leaf25']['entries'] + [
                           (0x16E48, 'pwr_brd_load'), (0xAE92, 'tick_count'),
                           (0xF14E, 'mac_ind_rd'), (0x3BAA, 'fr_rate_desc')],
                       free=STEPS['leaf25']['free'][:-2] + ['f_16e48e', 'f_ae92e', 'f_f14ee', 'f_3baae',
                                                           'append2', 'append'])

# leaf27: memcmp 0x18118 (os/libc2.c)
STEPS['leaf27'] = dict(STEPS['leaf26'], auto=STEPS['leaf26']['auto'] + ['libc2.c'],
                       entries=STEPS['leaf26']['entries'] + [(0x18118, 'os_memcmp')],
                       free=STEPS['leaf26']['free'][:-2] + ['f_18118e', 'append2', 'append'])

# leaf28: MAC pool count 0xB2E0, reorder table clear 0x14924, static event registration
# 0x6DD0, counted list push 0x7B9E (os/events.c)
STEPS['leaf28'] = dict(STEPS['leaf27'], auto=STEPS['leaf27']['auto'] + ['events.c'],
                       entries=STEPS['leaf27']['entries'] + [
                           (0xB2E0, 'mq_count'), (0x14924, 'ba_tbl_clear'),
                           (0x6DD0, 'ev_register_all'), (0x7B9E, 'list_push')],
                       free=STEPS['leaf27']['free'][:-2] + ['f_b2e0e', 'f_14924e', 'f_6dd0e', 'f_7b9ee',
                                                           'append2', 'append'])

# leaf29: LED/GPIO states, DMA channel off, tick count 2, name copy, thread 1 create
# (os/led.c); MAC bits, SQRAM slot entries, station flag, ROM event calls, slot
# clear (os/sq_entry.c)
STEPS['leaf29'] = dict(STEPS['leaf28'], auto=STEPS['leaf28']['auto'] + ['led.c', 'sq_entry.c'],
                       entries=STEPS['leaf28']['entries'] + [(0x1666E, 'led_init'), (0x1669A, 'led_off'), (0x166BC, 'led_mode2'), (0x166E2, 'led_mode1'), (0x1255E, 'dma_ch_off'), (0xAE6C, 'tick_count2'), (0x89E4, 'name32_cpy'), (0x548C, 'thr1_create'), (0xF3F2, 'mac_e80_b2'), (0x103E2, 'mac_514_bits'), (0x124C2, 'mac_c14_magic'), (0xB588, 'sq_ent'), (0xB5A0, 'sq_ent_20'), (0xB5BA, 'sq_ent_60'), (0x8194, 'sta_flag5'), (0x7EA, 'rtos_ev_get'), (0x802, 'rtos_ev_set'), (0x906, 'slot_clr')],
                       free=STEPS['leaf28']['free'][:-2] + ['f_1666ee', 'f_1669ae', 'f_166bce', 'f_166e2e', 'f_1255ee', 'f_ae6ce', 'f_89e4e', 'f_548ce', 'f_f3f2e', 'f_103e2e', 'f_124c2e', 'f_b588e', 'f_b5a0e', 'f_b5bae', 'f_8194e', 'f_7eae', 'f_802e', 'f_906e', 'append2', 'append'])

def _l29(mods, syms):
    e = [x for x in STEPS['leaf29']['entries'] if x not in STEPS['leaf28']['entries'] and x[1] in syms]
    return dict(STEPS['leaf28'], auto=STEPS['leaf28']['auto'] + mods,
                entries=STEPS['leaf28']['entries'] + e,
                free=STEPS['leaf28']['free'][:-2] + [f'f_{x[0]:x}e' for x in e] + ['append2', 'append'])
_L7 = ('led_init', 'led_off', 'led_mode2', 'led_mode1', 'dma_ch_off', 'tick_count2', 'name32_cpy', 'thr1_create')
_L8 = ('mac_e80_b2', 'mac_514_bits', 'mac_c14_magic', 'sq_ent', 'sq_ent_20', 'sq_ent_60', 'sta_flag5',
       'rtos_ev_get', 'rtos_ev_set', 'slot_clr')
STEPS['leaf29a'] = _l29(['led.c', 'sq_entry.c'], _L7)
STEPS['leaf29b'] = _l29(['led.c', 'sq_entry.c'], _L8)

# leaf30: TIM partial virtual bitmap update 0x96A0, indirect MAC write 0xF190 (os/tim.c)
STEPS['leaf30'] = dict(STEPS['leaf29'], auto=STEPS['leaf29']['auto'] + ['tim.c'],
                       entries=STEPS['leaf29']['entries'] + [
                           (0x96A0, 'tim_update'), (0xF190, 'mac_ind_wr')],
                       free=STEPS['leaf29']['free'][:-2] + ['f_96a0e', 'f_f190e', 'append2', 'append'])

# leaf31: the ARM C library - memcpy 0x18190 / 0x1826C, memset 0x18218, memclr 0x1822C,
# 64-bit division 0x180C8 (+ 0x182E8) (os/libc3.c, os/ldiv.S) - ARM entry stubs
STEPS['leaf31'] = dict(STEPS['leaf30'], auto=STEPS['leaf30']['auto'] + ['libc3.c', 'ldiv.S'],
                       entries=STEPS['leaf30']['entries'] + [
                           (0x18190, 'os_aeabi_memcpy'), (0x1826C, 'os_aeabi_memcpy'),
                           (0x18218, 'os_aeabi_memset'), (0x1822C, 'os_aeabi_memclr'),
                           (0x180C8, 'os_ldivmod')],
                       free=STEPS['leaf30']['free'][:-2] + ['f_180c8e', 'f_18190e', 'f_18218e', 'f_1822ce',
                                                           'f_1826ce', 'f_182e8', 'append2', 'append'])

# leaf32: station hash lookup 0x7D18, MAC context init 0x757C (os/sta_hash.c); BSS
# records init 0x903C, element 0xC4 0x888A (os/bss_tbl.c); rate tables to the MAC
# 0x13442 / 0x13518 (+ its b.w 0x1349A) (os/rate_load.c)
STEPS['leaf32'] = dict(STEPS['leaf31'], auto=STEPS['leaf31']['auto'] + ['sta_hash.c', 'bss_tbl.c', 'rate_load.c'],
                       entries=STEPS['leaf31']['entries'] + [(0x7D18, 'sta_hash_find'), (0x757C, 'mac_ctx_init'), (0x903C, 'bss_tbl_init'), (0x888A, 'ie_c4_build'), (0x13442, 'rt_hw_tbl_load'), (0x1349A, 'rt_cls_tbl_load'), (0x13518, 'rt_cls_tbl_load')],
                       free=STEPS['leaf31']['free'][:-2] + ['f_7d18e', 'f_757ce', 'f_903ce', 'f_888ae', 'f_13442e', 'f_13518e', 'append2', 'append'])

# leaf33: DFS radar detection 0x169A6 (os/dfs2.c), rate table 2 to the MAC 0x132FA /
# 0x1343C (os/rate_load2.c), beacon / element helpers (os/bcn_ie.c), cipher key
# load, thread 4, board L1, DMA ack, station words, ROM queue calls
STEPS['leaf33'] = dict(STEPS['leaf32'], auto=STEPS['leaf32']['auto'] + ['dfs2.c', 'rate_load2.c', 'bcn_ie.c'],
                       entries=STEPS['leaf32']['entries'] + [(0x169A6, 'dfs_detect'), (0x132FA, 'rt_tbl2_load'), (0x1343C, 'rt_tbl2_load'), (0x9C6C, 'bcn_ie_set_a'), (0x9C98, 'bcn_ie_clr_a'), (0x9CC4, 'bcn_ie_set_b'), (0x9CFC, 'bcn_ie_set_c'), (0x8928, 'ie_cp_pwr_envelope'), (0x8942, 'ie_cp_rsn'), (0x8958, 'ie_2a_build'), (0x897C, 'ie_cp_csa'), (0x89AC, 'ie_cp_pwr_constraint'), (0x89C8, 'ie_cp_country'), (0x12D9E, 'hwc_tkip_key'), (0x6D74, 'thr4_create'), (0x18000, 'bd_l1'), (0xEFBC, 'dma_wait_ack'), (0x81E8, 'sta_w30'), (0x81FE, 'sta_w34'), (0x91E, 'rom_q_91e'), (0x8DE, 'rom_q_8de'), (0x8F4, 'rom_q_8f4')],
                       free=STEPS['leaf32']['free'][:-2] + ['f_169a6e', 'f_132fae', 'f_9c6ce', 'f_9c98e', 'f_9cc4e', 'f_9cfce', 'f_8928e', 'f_8942e', 'f_8958e', 'f_897ce', 'f_89ace', 'f_89c8e', 'f_12d9ee', 'f_6d74e', 'f_18000e', 'f_efbce', 'f_81e8e', 'f_81fee', 'f_91ee', 'f_8dee', 'f_8f4e', 'append2', 'append'])

# leaf34: TX queue enqueue 0x1387E (os/txenq.c); thread 2 create 0x2B70, key block load
# 0x78D2, DFS tick 0x16B3E, message take 0x736C, station context 0x7EE8
STEPS['leaf34'] = dict(STEPS['leaf33'], auto=STEPS['leaf33']['auto'] + ['txenq.c'],
                       entries=STEPS['leaf33']['entries'] + [(0x1387E, 'txq_enqueue'), (0x2B70, 'thr2_create'), (0x78D2, 'tkip_key_load'), (0x16B3E, 'dfs_tick'), (0x736C, 'msg_take'), (0x7EE8, 'sta_find_ctx')],
                       free=STEPS['leaf33']['free'][:-2] + ['f_1387ee', 'f_2b70e', 'f_78d2e', 'f_16b3ee', 'f_736ce', 'f_7ee8e', 'append2', 'append'])

# leaf35: beacon / probe response builder 0x8A04 (os/bcnbuild.c), board TX power to the RF
# 0x16CA8 (os/txpwr_brd.c), per-frame TX encryption 0x3A78 (os/txcrypt.c), airtime tick
# tables 0xAF20 and per-station A-MPDU limits 0x9F42 (os/airtime.c), and the small
# helpers they called (os/ie_find.c)
STEPS['leaf35'] = dict(STEPS['leaf34'], auto=STEPS['leaf34']['auto'] + ['ie_find.c', 'bcnbuild.c', 'txpwr_brd.c', 'txcrypt.c', 'airtime.c'],
                       entries=STEPS['leaf34']['entries'] + [(0x8858, 'ie_cp_wsc_probe'), (0x887C, 'ie_cp_wpa'), (0x17AFE, 'cfg_bd_flags'), (0x12D98, 'ret_zero'), (0x16438, 'tid_queue'), (0x792C, 'mbox_wait'), (0xAEDA, 'tick_count3'), (0x2C78, 'rx_stat_log'), (0x8EBA, 'ie_find'), (0x131D8, 'rt_tbl_reset'), (0x8A04, 'bcn_build'), (0x16CA8, 'pwr_brd_load2'), (0x3A78, 'tx_encrypt'), (0xAF20, 'tick_tbl_init'), (0x9F42, 'sta_ampdu_lim')],
                       free=STEPS['leaf34']['free'][:-2] + ['f_8858e', 'f_887ce', 'f_17afee', 'f_16438e', 'f_792ce', 'f_aedae', 'f_2c78e', 'f_8ebae', 'f_131d8e', 'f_8a04e', 'f_16ca8e', 'f_3a78e', 'f_af20e', 'f_9f42e', 'append2', 'append'])

# leaf36: buffer pool (header / range check / free 0x7A3A / 0x7B2C / 0x7A60, + its b.w 0x2C74),
# MAC 0xA2E4, block 0x90CE, ARM barrier 0x428; HT element patching
# 0x8EDE / 0x8F94, rate state init 0xF31A (os/ie_ht.c); TX queue remove 0x139B4
# (os/txrm.c); TX descriptor post / synchronous send 0x12E42 / 0x12F90 (os/txdesc.c)
STEPS['leaf36'] = dict(STEPS['leaf35'], auto=STEPS['leaf35']['auto'] + ['ie_ht.c', 'txrm.c', 'txdesc.c'],
                       entries=STEPS['leaf35']['entries'] + [(0x7A3A, 'buf_hdr'), (0x7B2C, 'ptr_bad'), (0x7A60, 'buf_free'), (0x2C74, 'buf_free'), (0xFE26, 'mac_a2e4'), (0x90CE, 'ie_cp_wsc_beacon'), (0x428, 'os_dsb'), (0x8EDE, 'ie_ht_set_a'), (0x8F94, 'ie_ht_set_b'), (0xF31A, 'rate_state_init'), (0x139B4, 'txq_remove'), (0x12E42, 'tx_desc_post'), (0x12F90, 'hwc_ccmp_rx_dma')],
                       free=STEPS['leaf35']['free'][:-2] + ['f_7a3ae', 'f_7b2ce', 'f_7a60e', 'f_90cee', 'f_8edee', 'f_8f94e', 'f_f31ae', 'f_139b4e', 'f_12e42e', 'f_12f90e', 'append2', 'append'])

# leaf37: buffer pool init 0x7938, TX queue flush 0x136A0 (os/bufpool.c), TX reclaim 0xFAC2
# (os/txreclaim.c), RX decryption dispatch 0x5738 (os/rxcrypt.c), TX hardware submit
# 0xF802 / 0x3448 (os/txsubmit.c)
STEPS['leaf37'] = dict(STEPS['leaf36'], auto=STEPS['leaf36']['auto'] + ['bufpool.c', 'txreclaim.c', 'rxcrypt.c', 'txsubmit.c'],
                       entries=STEPS['leaf36']['entries'] + [(0x7938, 'pool_init'), (0x136A0, 'txq_flush'), (0xFAC2, 'tx_reclaim_all'), (0x5738, 'rx_decrypt'), (0xF802, 'tx_hw_submit'), (0x3448, 'tx_submit_key')],
                       free=STEPS['leaf36']['free'][:-2] + ['f_7938e', 'f_136a0e', 'f_fac2e', 'f_5738e', 'f_f802e', 'f_3448e', 'append2', 'append'])

# leaf38: the firmware beacon template 0x90F4 (os/bcntmpl.c); pool alloc / count / ref,
# TIM update gate, reorder table read, MAC 0x254, DMA start, list init, CAU table load
# (os/buf_alloc.c)
STEPS['leaf38'] = dict(STEPS['leaf37'], auto=STEPS['leaf37']['auto'] + ['bcntmpl.c', 'buf_alloc.c'],
                       entries=STEPS['leaf37']['entries'] + [(0x90F4, 'bcn_tmpl'), (0x79CC, 'buf_alloc'), (0x97A2, 'tim_update_if'), (0xF090, 'ba_tbl_rd'), (0x10424, 'mac_254_clr'), (0xF040, 'dma_start'), (0x7B1A, 'pool_free_cnt'), (0x7B5C, 'dl_init'), (0x7AA6, 'buf_ref'), (0x105C2, 'cau_tbl_load')],
                       free=STEPS['leaf37']['free'][:-2] + ['f_90f4e', 'f_79cce', 'f_97a2e', 'f_f090e', 'f_10424e', 'f_f040e', 'f_7b1ae', 'f_7b5ce', 'f_7aa6e', 'f_105c2e', 'append2', 'append'])

def _l38(syms):
    e = [x for x in STEPS['leaf38']['entries'] if x not in STEPS['leaf37']['entries'] and x[1] in syms]
    return dict(STEPS['leaf37'], auto=STEPS['leaf37']['auto'] + ['bcntmpl.c', 'buf_alloc.c'],
                entries=STEPS['leaf37']['entries'] + e,
                free=STEPS['leaf37']['free'][:-2] + [f'f_{x[0]:x}e' for x in e if f'f_{x[0]:x}e' in REGIONS] + ['append2', 'append'])
STEPS['leaf38a'] = _l38(('bcn_tmpl',))
STEPS['leaf38b'] = _l38(('buf_alloc', 'tim_update_if', 'ba_tbl_rd', 'mac_254_clr', 'dma_start', 'pool_free_cnt', 'dl_init', 'buf_ref', 'cau_tbl_load'))

# leaf39: TX queue scheduler 0x13A54 (os/txsched.c), RX reclaim / power-save aging / BA flush
# 0x5172 / 0x4CB6 / 0x142F6 (os/rxreclaim.c), DMA chain kick / CAU band tables / RF table
# select 0x5354 / 0x16EEE / 0x16F5E (os/dma_chain.c), null-data frame 0x5242 (os/nullfr.c),
# PS-Poll handling 0x5CD0 (os/pspoll.c)
STEPS['leaf39'] = dict(STEPS['leaf38'], auto=STEPS['leaf38']['auto'] + ['txsched.c', 'rxreclaim.c', 'dma_chain.c', 'nullfr.c', 'pspoll.c'],
                       entries=STEPS['leaf38']['entries'] + [(0x13A54, 'txq_sched'), (0x5172, 'rx_buf_reclaim'), (0x4CB6, 'ps_buf_age'), (0x142F6, 'ba_flush'), (0x5354, 'dma_chain_kick'), (0x16EEE, 'cau_band_tables'), (0x16F5E, 'rf_tbl_sel'), (0x5242, 'null_send'), (0x5CD0, 'ps_poll')],
                       free=STEPS['leaf38']['free'][:-2] + ['f_13a54e', 'f_5172e', 'f_4cb6e', 'f_142f6e', 'f_5354e', 'f_16eeee', 'f_16f5ee', 'f_5242e', 'f_5cd0e', 'append2', 'append'])

# leaf40: TX completion handling 0x2CB2 (os/txdone.c); power-save enqueue 0x8212, DMA
# transfer 0xEFD2, RX descriptor post 0x123E4, TX kick 0x13FD2 (os/ps_queue.c); HT op-mode
# 0x8F46, probe response 0x8C1E (os/probe_resp.c)
STEPS['leaf40'] = dict(STEPS['leaf39'], auto=STEPS['leaf39']['auto'] + ['txdone.c', 'ps_queue.c', 'probe_resp.c'],
                       entries=STEPS['leaf39']['entries'] + [(0x2CB2, 'tx_done'), (0x8212, 'ps_enqueue'), (0xEFD2, 'dma_xfer'), (0x123E4, 'rx_desc_post'), (0x13FD2, 'txq_kick'), (0x8F46, 'ht_opmode_set'), (0x8C1E, 'probe_build')],
                       free=STEPS['leaf39']['free'][:-2] + ['f_2cb2e', 'f_8212e', 'f_efd2e', 'f_123e4e', 'f_13fd2e', 'f_8f46e', 'f_8c1ee', 'append2', 'append'])

# leaf41: small runtime helpers: MAC table find, RX status pop, station HT
# capability, country element, MAC 0x254 handshake, RX descriptor peek, pool alloc by length,
# BA sequence get / inc, event flags, MAC offset sync; power-save delivery / U-APSD 0x58B4 and the
# received PM bit 0x5BC2 (os/psdeliver.c)
STEPS['leaf41'] = dict(STEPS['leaf40'], auto=STEPS['leaf40']['auto'] + ['psdeliver.c'],
                       entries=STEPS['leaf40']['entries'] + [(0x58B4, 'ps_deliver'), (0x5BC2, 'ps_rx_update'), (0x10044, 'mac_tbl_find'), (0x3BE6, 'rx_stat_pop'), (0x8110, 'sta_ht40'), (0x814A, 'sta_ht_cap'), (0x818A, 'cfg_ec'), (0x9A58, 'ie_country_fix'), (0x103F8, 'mac_254_set_wait'), (0x123AC, 'rx_desc_peek'), (0x7A0A, 'buf_alloc2'), (0x2C5C, 'buf_alloc_len'), (0x8776, 'ba_seq_get'), (0x8780, 'ba_seq_inc'), (0xB69C, 'bss_cnt4'), (0x2C40, 'bss_evt_set'), (0x9EA8, 'rate_slot_clr'), (0x31CA, 'ac_mark'), (0x10434, 'mac_ofs_sync'), (0x12D94, 'ret_zero')],
                       free=STEPS['leaf40']['free'][:-2] + ['f_58b4e', 'f_5bc2e', 'f_10044e', 'f_3be6e', 'f_8110e', 'f_814ae', 'f_9a58e', 'f_103f8e', 'f_123ace', 'f_7a0ae', 'f_2c5ce', 'f_8780e', 'f_2c40e', 'f_9ea8e', 'f_31cae', 'f_10434e', 'append2', 'append'])

# leaf42: host RX DMA chain build 0x31D6 (os/rxchain.c), host TX frame preparation 0x3486
# (os/txprep.c)
STEPS['leaf42'] = dict(STEPS['leaf41'], auto=STEPS['leaf41']['auto'] + ['rxchain.c', 'txprep.c'],
                       entries=STEPS['leaf41']['entries'] + [(0x31D6, 'rx_chain_build'), (0x3486, 'tx_prepare')],
                       free=STEPS['leaf41']['free'][:-2] + ['f_31d6e', 'f_3486e', 'append2', 'append'])

# leaf43: one received frame 0x5E1E (os/rxframe.c), the RX data pass 0x6440 (os/rxdata.c),
# host TX descriptor to frame 0x3C1C (os/txhost.c), BAR match 0x1371A and popcount 0x4C8
# (os/ba_bar.c)
STEPS['leaf43'] = dict(STEPS['leaf42'], auto=STEPS['leaf42']['auto'] + ['ba_bar.c', 'rxframe.c', 'txhost.c', 'rxdata.c'],
                       entries=STEPS['leaf42']['entries'] + [(0x4C8, 'popcount'), (0x1371A, 'ba_bar_match'), (0x5E1E, 'rx_frame'), (0x3C1C, 'tx_from_host'), (0x6440, 'rx_data_pass')],
                       free=STEPS['leaf42']['free'][:-2] + ['f_4c8e', 'f_1371ae', 'f_5e1ee', 'f_3c1ce', 'f_6440e', 'append2', 'append'])

# leaf44: TX rate words / rate sets 0x81AC / 0x9FE6 / 0xA45A / 0xA536 (os/ratew.c), beacon
# intervals / timers / DTIM countdown 0xFEE8 / 0x10518 / 0xFC86 (os/dtim.c), busy loops
# 0x16C24 / 0x16C34 and CAU bus mode 4 read / write 0xE7DC / 0xE7F6 (os/delay2.S, pll_relock.S)
STEPS['leaf44'] = dict(STEPS['leaf43'], auto=STEPS['leaf43']['auto'] + ['ratew.c', 'dtim.c', 'delay2.S'],
                       entries=STEPS['leaf43']['entries'] + [(0x81AC, 'sta_ldpc'), (0x9FE6, 'rate_word'), (0xA45A, 'rate_set_add'), (0xA536, 'rate_set_build'), (0xFC86, 'dtim_tick'), (0x10518, 'bcn_timer_cfg'), (0xFEE8, 'bcn_intervals'), (0x16C24, 'delay'), (0x16C34, 'delay1k'), (0xE7DC, 'cau_read_m4'), (0xE7F6, 'cau_write_m4')],
                       free=STEPS['leaf43']['free'][:-2] + ['f_81ace', 'f_9fe6e', 'f_a45ae', 'f_a536e', 'f_fc86e', 'f_10518e', 'f_fee8e', 'f_16c24e', 'f_16c34e', 'f_e7dce', 'f_e7f6e', 'append2', 'append'])

# leaf45: small leaves (os/mac_defaults.c), channel switch 0x11796 (os/chansw.c), CSA countdown /
# beacon element / EDCA profile (os/csa.c), MAC ring re-sync + soft reset (os/macreset.c),
# RF chain mode 0x11B4E (os/rfmode.c), per-station rate table apply 0xA152 (os/rateapply.c);
# entries for the existing cau_orr8 / cau_bic (rf_leaf.S)
STEPS['leaf45'] = dict(STEPS['leaf44'], auto=STEPS['leaf44']['auto'] + ['mac_defaults.c', 'chansw.c', 'csa.c', 'macreset.c', 'rfmode.c', 'rateapply.c'],
                       entries=STEPS['leaf44']['entries'] + [(0x12210, 'cau_m4_bic'), (0x121C8, 'cau_m4_orr'), (0x1216A, 'cau_orr8'), (0x1072A, 'cau_bic'), (0xB1E4, 'ac_blk_clr'), (0xB576, 'mq_count_locked'), (0xF40C, 'mac_a510_def'), (0x14A56, 'bw_pair'), (0xF3EA, 'mac_a800_4'), (0x7924, 'pool_range'), (0x17AEC, 'cfg_8c'), (0x17AF2, 'cfg_8d'), (0x17AF8, 'cfg_8e'), (0x14A50, 'cfg_1ca98'), (0xFC32, 'tbtt_slot'), (0x11796, 'chan_switch'), (0x9490, 'csa_reset'), (0x9518, 'csa_ie_upd'), (0x955E, 'csa_ie_bss'), (0x956E, 'csa_tick'), (0x5636, 'rings_sync'), (0x5690, 'mac_soft_reset'), (0x11B4E, 'rf_mode_cfg'), (0xB1F8, 'edca_adapt'), (0xA152, 'rate_apply'), (0xB27E, 'rate_sta_set'), (0xA444, 'rate_sta_reset')],
                       free=STEPS['leaf44']['free'][:-2] + ['f_12210e', 'f_121c8e', 'f_1216ae', 'f_1072ae', 'f_b1e4e', 'f_b576e', 'f_f40ce', 'f_14a56e', 'f_f3eae', 'f_7924e', 'f_17aece', 'f_17af2e', 'f_17af8e', 'f_14a50e', 'f_fc32e', 'f_11796e', 'f_9490e', 'f_9518e', 'f_955ee', 'f_956ee', 'f_5636e', 'f_5690e', 'f_11b4ee', 'f_b1f8e', 'f_a152e', 'f_b27ee', 'f_a444e', 'append2', 'append'])

# leaf46: MAC interrupt service 0x6E2E (os/macisr.c), RX thread loop 0x6AC8 + host RX ring 3
# frame 0x61D4 (os/rxthread.c)
STEPS['leaf46'] = dict(STEPS['leaf45'], auto=STEPS['leaf45']['auto'] + ['macisr.c', 'rxthread.c'],
                       entries=STEPS['leaf45']['entries'] + [(0x6E2E, 'mac_isr'), (0x6AC8, 'rx_thread'), (0x61D4, 'rx_mgmt_frame')],
                       free=STEPS['leaf45']['free'][:-2] + ['f_6e2ee', 'f_6ac8e', 'f_61d4e', 'append2', 'append'])

# leaf47: the TX thread 0x4E0E and its whole stock subtree (os/txthr.c): TX events / hang watchdog,
# queue pick / stop / flush / drain, BA ageing, antenna statistics, QoS Null, NDP announcement
STEPS['leaf47'] = dict(STEPS['leaf46'], auto=STEPS['leaf46']['auto'] + ['txthr.c'],
                       entries=STEPS['leaf46']['entries'] + [(0x43BE, 'ant_stat_tick'), (0x33E4, 'tx_pick_q'), (0xF066, 'hdma_start'), (0x10440, 'txq_drain_hw'), (0x4C70, 'txq_flush_q'), (0x4B70, 'ba_age_tick'), (0x4C54, 'tx_ps_dispatch'), (0x4D5A, 'txq_stop_tick'), (0x45A2, 'qnull_send'), (0x48F4, 'ndpa_send'), (0x424E, 'tx_evt'), (0x4E0E, 'tx_thread')],
                       free=STEPS['leaf46']['free'][:-2] + ['f_43bee', 'f_33e4e', 'f_f066e', 'f_10440e', 'f_4c70e', 'f_4b70e', 'f_4c54e', 'f_4d5ae', 'f_45a2e', 'f_48f4e', 'f_424ee', 'f_4e0ee', 'append2', 'append'])

# leaf48: TX power calibration subtree (os/calpwr.c): per-rate power programming 0x16FBC, chain request
# 0xEE40, calibration engine 0x17C54 and its board-data getters / interpolation, PA bias 0x16FAE / 0x17B1C
STEPS['leaf48'] = dict(STEPS['leaf47'], auto=STEPS['leaf47']['auto'] + ['calpwr.c'],
                       entries=STEPS['leaf47']['entries'] + [(0x14B8E, 'pwr_mode_cls'), (0x14ADE, 'pwr_interp'), (0x17430, 'bd_pair_get'), (0x17B04, 'bd_pair_get2'), (0x11B40, 'cau_r41_set'), (0x17B1C, 'pa_bias_set'), (0x10D90, 'cal_tbl_find'), (0x17530, 'cal_grp_get'), (0x175B0, 'cal_h_get'), (0x176BA, 'cal_w_get'), (0x17722, 'cal_w0_get'), (0x1782C, 'cal_h2_get'), (0x1794A, 'cal_h3_get'), (0x17B72, 'ch_bracket'), (0x17C08, 'cal_seg_find'), (0x17C54, 'pwr_cal'), (0xEE40, 'pwr_entry'), (0x16FBC, 'pwr_chan_apply'), (0x16FAE, 'pa_bias_tick')],
                       free=STEPS['leaf47']['free'][:-2] + ['f_14b8ee', 'f_17430e', 'f_17b04e', 'f_11b40e', 'f_17b1ce', 'f_10d90e', 'f_17530e', 'f_175b0e', 'f_176bae', 'f_17722e', 'f_1782ce', 'f_1794ae', 'f_17b72e', 'f_17c08e', 'f_17c54e', 'f_ee40e', 'f_16fbce', 'f_16faee', 'append2', 'append'])

# leaf49: start-up (fw_init 0x660, sys_init 0x55A, radio state, station lists, thread creation, idle
# thread 0x5418), host command thread 0x2AF6 + tick, BA retransmit queue 0x14026 / 0x14264, radar
# detector set-up, MAC stop / ROM re-entry, host doorbell IRQ 0x7258, station rate set-up, airtime
# tick timer (passes the stock's 0x2C rate word explicitly), small handlers
LEAF49_DROP = ['f_105c2e', 'f_1216ae', 'f_1072ae']
STEPS['leaf49'] = dict(STEPS['leaf48'], auto=STEPS['leaf48']['auto'] + ['dfscfg.c', 'barq.c', 'macstop.c', 'reenter.S', 'host_irq.c', 'hostthr.c', 'init.c', 'sta_init.c'],
                       entries=STEPS['leaf48']['entries'] + [(0xE578, 'cau_tbl_wr'), (0x1677C, 'dfs_tbl_load'), (0x1681C, 'dfs_start'), (0x16824, 'dfs_stop'), (0x17A1C, 'bd_rec8_get'), (0x175E6, 'cal_h_clr'), (0x14026, 'ba_rtx_done'), (0x14264, 'ba_rtx_run'), (0xF380, 'tx_pause_drain'), (0x12376, 'fw_reenter'), (0x10E48, 'cau_chain_gate'), (0x860, 'irq_nop'), (0x533C, 'cb_nop'), (0xBAC, 'rf_fault_reset'), (0x5162, 'txpool_free'), (0x516C, 'thr3_wake'), (0x73AE, 'timer_start2'), (0x7258, 'host_irq'), (0x72B2, 'host_irq_ack'), (0x2AAC, 'host_tick'), (0x2AF6, 'host_thread'), (0x2BF8, 'thr2_wake'), (0x60C, 'cb_c2h'), (0x7C50, 'peer_pool_init'), (0x7CB6, 'sta_lists_init'), (0x4DA, 'radio_state_init'), (0x6E02, 'ev_nop_all'), (0x54AC, 'thr1_wake'), (0x6DA0, 'thr4_wake'), (0x50A8, 'thr3_create'), (0x55A, 'sys_init'), (0x660, 'fw_init'), (0x5418, 'idle_thread'), (0x111D8, 'rx_gain_step'), (0xA9F6, 'sta_rate_init'), (0xAA38, 'sta_init'), (0xB508, 'tick_tmr_init'), (0xB53A, 'sta_slot_init'), (0x8792, 'all_sta_init'), (0x8FFC, 'csa_arm')],
                       free=[k for k in STEPS['leaf48']['free'][:-2] if k not in LEAF49_DROP] + ['f_1677ce', 'f_1681ce', 'f_16824e', 'f_14026e', 'f_14264e', 'f_f380e', 'f_12376e', 'f_516ce', 'f_7258e', 'f_72b2e', 'f_2aace', 'f_2af6e', 'f_2bf8e', 'f_60ce', 'f_7c50e', 'f_7cb6e', 'f_4dae', 'f_6e02e', 'f_54ace', 'f_6da0e', 'f_50a8e', 'f_55ae', 'f_660e', 'f_5418e', 'f_111d8e', 'f_a9f6e', 'f_aa38e', 'f_b508e', 'f_b53ae', 'f_8792e', 'f_8ffce', 'append2', 'append'])

# leaf50: the stock code the inventory missed - airtime tick timer callback 0xB318 and its rate
# adaptation subtree (os/ratectl.c), timer trampoline 0xA5C (os/tramp.S), leaves the open code
# still called by STOCK() (os/bss_beacon.c), board table clears 0x174E8 / 0x17570
STEPS['leaf50'] = dict(STEPS['leaf49'], auto=STEPS['leaf49']['auto'] + ['ratectl.c', 'tramp.S', 'bss_beacon.c'],
                       entries=STEPS['leaf49']['entries'] + [(0x174E8, 'bd_a1_clr'), (0x17570, 'cal_grp_clr'), (0xB29E, 'rate_up_idx'), (0xAB2C, 'rate_hist_push'), (0xAAA0, 'rate_per'), (0xAB88, 'rate_better'), (0xAC6E, 'rate_probe_eval'), (0xAD46, 'rate_adapt'), (0x1482E, 'sta_air_accum'), (0x746E, 'minmaxavg'), (0x74B6, 'air_window'), (0xB318, 'airtime_tick'), (0xA5C, 'tmr_tramp'), (0x9B30, 'bss_bcn_on'), (0x9B58, 'bss_bcn_off'), (0x9B9A, 'bss_csa_set'), (0xAB58, 'ac_dis'), (0xAB6A, 'ac_en'), (0xAE08, 'tx_stat_acc'), (0x72CE, 'irq_hif_ack4'), (0x72EC, 'irq_hif_ack8'), (0x6E22, 'irq_mac_mask'), (0x724C, 'irq_host_mask'), (0xBBE, 'host_tick_cb')],
                       free=STEPS['leaf49']['free'][:-2] + ['f_174e8e', 'f_17570e', 'f_b29ee', 'f_ab2ce', 'f_aaa0e', 'f_ab88e', 'f_ac6ee', 'f_ad46e', 'f_1482ee', 'f_746ee', 'f_74b6e', 'f_b318e', 'f_a5ce', 'f_9b30e', 'f_9b58e', 'f_9b9ae', 'f_72cee', 'f_72ece', 'f_6e22e', 'f_724ce', 'f_bbee', 'append2', 'append'])

# ---- feature steps (behaviour changes, each with its own on-air probe) ----
# bcn1: the open firmware announces itself (GET_HW_SPEC release 0x0702F001), so the
# driver builds the beacons with mac80211 and leaves client power save to it (C1)
STEPS['bcn1'] = dict(STEPS['leaf50'], defs=['-DOS_FW_RELEASE=0x0702F001'])
# bcn2: no firmware beacon in the air - the template's frame length is zeroed (C2;
# experiment 'slot descriptor byte 0 = 0' did not stop it)
STEPS['bcn2'] = dict(STEPS['bcn1'], defs=STEPS['bcn1']['defs'] + ['-DOS_NO_FW_BEACON'])
# txs1: per-frame TX status for the host (bit 31 valid, bit 0 ACK, retries) through the existing
# status report piggybacked on returned host descriptors; release 7.2.240.2 tells the driver
STEPS['txs1'] = dict(STEPS['bcn2'], defs=['-DOS_FW_RELEASE=0x0702F002', '-DOS_NO_FW_BEACON', '-DOS_TXSTATUS'])
# ps1: PS-Poll handed to the host (mac80211 releases the buffered frame), release 7.2.240.3
STEPS['ps1'] = dict(STEPS['txs1'], defs=['-DOS_FW_RELEASE=0x0702F003', '-DOS_NO_FW_BEACON', '-DOS_TXSTATUS', '-DOS_PSPOLL_HOST'])
STEPS['mesh1'] = dict(STEPS['ps1'], defs=['-DOS_FW_RELEASE=0x0702F004', '-DOS_NO_FW_BEACON', '-DOS_TXSTATUS', '-DOS_PSPOLL_HOST', '-DOS_MESH_RX'])
STEPS['mesh2'] = dict(STEPS['mesh1'], defs=['-DOS_FW_RELEASE=0x0702F005', '-DOS_NO_FW_BEACON', '-DOS_TXSTATUS', '-DOS_PSPOLL_HOST', '-DOS_MESH_RX', '-DOS_MESH_TX'])
STEPS['mesh3'] = dict(STEPS['mesh2'], defs=['-DOS_FW_RELEASE=0x0702F006', '-DOS_NO_FW_BEACON', '-DOS_TXSTATUS', '-DOS_PSPOLL_HOST', '-DOS_MESH_RX', '-DOS_MESH_TX', '-DOS_MESH_RXHW'])
STEPS['rxflag1'] = dict(STEPS['mesh3'], defs=['-DOS_FW_RELEASE=0x0702F008', '-DOS_NO_FW_BEACON', '-DOS_TXSTATUS', '-DOS_PSPOLL_HOST', '-DOS_MESH_RX', '-DOS_MESH_TX', '-DOS_MESH_RXHW', '-DOS_RXD_DECFLAG'])
STEPS['gtk1'] = dict(STEPS['rxflag1'], defs=['-DOS_FW_RELEASE=0x0702F009', '-DOS_NO_FW_BEACON', '-DOS_TXSTATUS', '-DOS_PSPOLL_HOST', '-DOS_MESH_RX', '-DOS_MESH_TX', '-DOS_MESH_RXHW', '-DOS_RXD_DECFLAG', '-DOS_MESH_RXGTK_HOST'])
STEPS['gtk2'] = dict(STEPS['gtk1'], defs=['-DOS_FW_RELEASE=0x0702F00A', '-DOS_NO_FW_BEACON', '-DOS_TXSTATUS', '-DOS_PSPOLL_HOST', '-DOS_MESH_RX', '-DOS_MESH_TX', '-DOS_MESH_RXHW', '-DOS_RXD_DECFLAG', '-DOS_MESH_RXGTK_HOST', '-DOS_MESH_RXGTK_HW'])
# txs2: retries of block-ack queue frames in the host report (resubmissions, not limit - B(p) = 13)
STEPS['txs2'] = dict(STEPS['gtk2'], defs=['-DOS_FW_RELEASE=0x0702F00B', '-DOS_NO_FW_BEACON', '-DOS_TXSTATUS', '-DOS_PSPOLL_HOST', '-DOS_MESH_RX', '-DOS_MESH_TX', '-DOS_MESH_RXHW', '-DOS_RXD_DECFLAG', '-DOS_MESH_RXGTK_HOST', '-DOS_MESH_RXGTK_HW', '-DOS_TXSTATUS_BA'])
# rxpn1: raw CCMP header of a decrypted frame in the host descriptor (bytes 32..39, flag 0x02): replay check by mac80211
STEPS['rxpn1'] = dict(STEPS['txs2'], defs=['-DOS_FW_RELEASE=0x0702F00C', '-DOS_NO_FW_BEACON', '-DOS_TXSTATUS', '-DOS_PSPOLL_HOST', '-DOS_MESH_RX', '-DOS_MESH_TX', '-DOS_MESH_RXHW', '-DOS_RXD_DECFLAG', '-DOS_MESH_RXGTK_HOST', '-DOS_MESH_RXGTK_HW', '-DOS_TXSTATUS_BA', '-DOS_RXD_PN'])

# ra1: 2-stream peer at 20 MHz - ladder MCS 1..7 + 12..15 (single-stream 3..7 replace 9..11)
STEPS['ra1'] = dict(STEPS['rxpn1'], defs=['-DOS_FW_RELEASE=0x0702F00D'] + STEPS['rxpn1']['defs'][1:] + ['-DOS_RA_1SS'])
# ra2: host command 0x11F0 - new rate block of a station, ladder rebuilt in place (iw set bitrates), release 7.2.240.14
STEPS['ra2'] = dict(STEPS['ra1'], defs=['-DOS_FW_RELEASE=0x0702F00E'] + STEPS['ra1']['defs'][1:] + ['-DOS_STA_RATES'])
# ra3: our own group frames flooded back by a mesh peer dropped in rx_data_pass (addr3 = one of our BSS MACs), release 7.2.240.15
STEPS['ra3'] = dict(STEPS['ra2'], defs=['-DOS_FW_RELEASE=0x0702F00F'] + STEPS['ra2']['defs'][1:] + ['-DOS_MESH_ECHO_DROP'])
# ra4: SET_STA_RATES (0x11F0) also rebuilds the peer's CAM entry (sta_rates), release 7.2.240.16
STEPS['ra4'] = dict(STEPS['ra3'], defs=['-DOS_FW_RELEASE=0x0702F010'] + STEPS['ra3']['defs'][1:] + ['-DOS_STA_RATES_CAM'])
# ra5: 40 MHz ladder for a 2-stream peer - 20 MHz MCS 1..2, 40 MHz single-stream 1..7 then 12..15, release 7.2.240.17
STEPS['ra5'] = dict(STEPS['ra4'], defs=['-DOS_FW_RELEASE=0x0702F011'] + STEPS['ra4']['defs'][1:] + ['-DOS_RA_1SS_HT40'])
# scrub1: no stock byte left in the code area - every byte still equal to stock outside open code,
# entry stubs and call sites becomes the trap 0xDEFE (udf #0xfe), release 7.2.240.18
# The board callbacks st+0x110 / st+0x11C pointed at stock 0x16E92 / 0xEAD4 (no redirected entry:
# stock code still run, found by the scrub1 bisection) - now the open board_rf_tbl / rt_cls.
STEPS['scrub1'] = dict(STEPS['ra5'], defs=['-DOS_FW_RELEASE=0x0702F012'] + STEPS['ra5']['defs'][1:] + ['-DOS_OPEN_BOARD_CBS'],
                       auto=STEPS['ra5']['auto'] + ['rf_board.c'], scrub=True)
# start1a: the MAC interrupt dispatcher 0xB4A (called by the ARM IRQ hook 0x3AC) open-source
# (os/irq.c), entry-redirected; its stock body joins the scrubbed bytes.  Release 7.2.240.19
STEPS['start1a'] = dict(STEPS['scrub1'], defs=['-DOS_FW_RELEASE=0x0702F013'] + STEPS['scrub1']['defs'][1:],
                        auto=STEPS['scrub1']['auto'] + ['irq.c'],
                        entries=STEPS['scrub1']['entries'] + [(0xB4A, 'irq_dispatch')],
                        keep_stock=[r for r in STARTUP_STOCK if r != (0xB4A, 0xBAC)])
# start1b: main 0x5DE open-source (os/main.c, also does 0x3C0: ROM kernel RAM clear and hooks, fw_init
# hook pointing at the open fw_init), entry-redirected; 0x3C0-0x40B and main's body join the scrubbed
# bytes.  The hooks 0x188 (caches/MMU) and 0x3AC (IRQ) stay stock until start1c.  Release 7.2.240.20
STEPS['start1b'] = dict(STEPS['start1a'], defs=['-DOS_FW_RELEASE=0x0702F014'] + STEPS['start1a']['defs'][1:],
                        auto=STEPS['start1a']['auto'] + ['main.c'],
                        entries=STEPS['start1a']['entries'] + [(0x5DE, 'os_main')],
                        keep_stock=[(0x200, 0x3C0), (0x40C, 0x4C8), (0x185D8, 0x18690)])
# start1c: the ROM hooks open-source (os/hooks.S): caches / MMU / mode stacks (stock 0x188) and the
# IRQ hook (stock 0x3AC: dispatcher, back into the ROM); main stores their addresses.  Still stock:
# exception vectors 0x394-0x3BF (the vector table points there), ROM re-entry 0x40C, two pool words,
# the stack size helper 0x364 that __user_initial_stackheap 0x185D8 calls (found by the branch scan).
STEPS['start1c'] = dict(STEPS['start1b'], defs=['-DOS_FW_RELEASE=0x0702F015'] + STEPS['start1b']['defs'][1:] + ['-DOS_OPEN_HOOKS'],
                        auto=STEPS['start1b']['auto'] + ['hooks.S'],
                        keep_stock=[(0x364, 0x3C0), (0x40C, 0x428), (0x470, 0x480), (0x49C, 0x4A0), (0x4C4, 0x4C8),
                                    (0x185D8, 0x18690)])   # 0x364 + pool: stack size helper of 0x185D8
# start1d: vectors and reset open-source (os/vectors.S at 0x0, os/boot.c: the five scatter-load operations,
# then main) - no stock start-up code left: scrubbing starts at 0x0, nothing kept.  Release 7.2.240.22
STEPS['start1d'] = dict(STEPS['start1c'], defs=['-DOS_FW_RELEASE=0x0702F016'] + STEPS['start1c']['defs'][1:],
                        place=dict(STEPS['start1c']['place'], r_vec=['vectors.S']),
                        auto=STEPS['start1c']['auto'] + ['boot.c'],
                        keep_stock=[], scrub_area=(0x0, 0x18690))
# own1: hooks.S rewritten (start1c transcribed stock 0x188 instruction for instruction)
STEPS['own1'] = dict(STEPS['start1d'], defs=['-DOS_FW_RELEASE=0x0702F017'] + STEPS['start1d']['defs'][1:])
# data1a: the stock scatter-load table, read only by the stock __main (gone since start1d)
STEPS['data1a'] = dict(STEPS['own1'], defs=['-DOS_FW_RELEASE=0x0702F018'] + STEPS['own1']['defs'][1:],
                       data_dead=[(0x186C0, 0x18710, 'scatter-load table of the stock __main; os/boot.c')])
# data1b: initial SQRAM data from a committed source, stored raw; the stock LZ77 blob goes
STEPS['data1b'] = dict(STEPS['data1a'], defs=['-DOS_FW_RELEASE=0x0702F019'] + STEPS['data1a']['defs'][1:] + ['-DOS_SQINIT_RAW'],
                       sqinit='os/data/sqram_init.txt',
                       data_dead=STEPS['data1a']['data_dead'] + [(0x1AD14, 0x1BE60, 'stock copy source + LZ77 blob; os/data/sqram_init.txt')])
# data1c0: the in-place data 0x18690-0x1AD14 written from os/data/dtcm_data.txt - provenance only,
# the image is data1b's byte for byte (same release on purpose)
STEPS['data1c0'] = dict(STEPS['data1b'], dtcm_data='os/data/dtcm_data.txt',
                        data_dead=[(0x1AD14, 0x1BE60, 'stock copy source + LZ77 blob; os/data/sqram_init.txt')])
# data1c1: the IRQ table 0x18CA0 points at the open handlers, not through their entry stubs
STEPS['data1c1'] = dict(STEPS['data1c0'], defs=['-DOS_FW_RELEASE=0x0702F01A'] + STEPS['data1c0']['defs'][1:])
# data1c2: the three buffer pool names (read by nobody) are ours
STEPS['data1c2'] = dict(STEPS['data1c1'], defs=['-DOS_FW_RELEASE=0x0702F01B'] + STEPS['data1c1']['defs'][1:])
# own2: mac_ind_wr / ch_freq rewritten - gcc no longer emits 16 bytes equal to stock armcc code
STEPS['own2'] = dict(STEPS['data1c2'], defs=['-DOS_FW_RELEASE=0x0702F01C'] + STEPS['data1c2']['defs'][1:])
# data1d-b: HT and legacy kb/s tables (0x19260, 0x19470) built at boot from the 802.11 parameters
STEPS['data1db'] = dict(STEPS['own2'], defs=['-DOS_FW_RELEASE=0x0702F01D'] + STEPS['own2']['defs'][1:] + ['-DOS_RATETAB'],
                        auto=STEPS['own2']['auto'] + ['ratetab.c'])
# data1d-d: MAC rate table 1 (0x194A8-0x1979C) built at boot (rates from 802.11, flags by declared rules)
STEPS['data1dd'] = dict(STEPS['data1db'], defs=['-DOS_FW_RELEASE=0x0702F01E'] + STEPS['data1db']['defs'][1:] + ['-DOS_MACRT'])
# data1d-e: response rate index tables (0x19220-0x19260) built at boot from 802.11, template zero
STEPS['data1de'] = dict(STEPS['data1dd'], defs=['-DOS_FW_RELEASE=0x0702F01F'] + STEPS['data1dd']['defs'][1:] + ['-DOS_MACRT2'])
# data1d-f: airtime tick tables 0x18EA8-0x18FA0 zero in the image (tick_tbl_init computes them)
STEPS['data1df'] = dict(STEPS['data1de'], defs=['-DOS_FW_RELEASE=0x0702F020'] + STEPS['data1de']['defs'][1:])
# data1d-g: rate code lists, code / index pairs, statistics slots, TID maps built at boot
STEPS['data1dg'] = dict(STEPS['data1df'], defs=['-DOS_FW_RELEASE=0x0702F021'] + STEPS['data1df']['defs'][1:] + ['-DOS_RATESETS'])
# data1d-j: small SQRAM tables built at boot (os/sqinit.c)
STEPS['data1dj'] = dict(STEPS['data1dg'], defs=['-DOS_FW_RELEASE=0x0702F022'] + STEPS['data1dg']['defs'][1:] + ['-DOS_SQGEN'],
                        auto=STEPS['data1dg']['auto'] + ['sqinit.c'])
# data1d-k: the initial values of the globals set at boot (os/ginit.c), the sources hold zeros
STEPS['data1dk'] = dict(STEPS['data1dj'], defs=['-DOS_FW_RELEASE=0x0702F023'] + STEPS['data1dj']['defs'][1:] + ['-DOS_GINIT'],
                        auto=STEPS['data1dj']['auto'] + ['ginit.c'])
# chip1: data1dk with nothing placed on the code words the chip rewrites (CHIP_PATCHED)
STEPS['chip1'] = dict(STEPS['data1dk'], defs=['-DOS_FW_RELEASE=0x0702F024'] + STEPS['data1dk']['defs'][1:],
                      keepout=CHIP_PATCHED)
# chip2: chip1 with ba_setup clamping as the chip-patched stock does (window <= 64 kept)
STEPS['chip2'] = dict(STEPS['chip1'], defs=['-DOS_FW_RELEASE=0x0702F025'] + STEPS['chip1']['defs'][1:] + ['-DOS_CHIP_BA'])
# build1: data1dk built without the stock image (frame by rule, committed veneers os/veneers.S);
# same release on purpose: the image must be data1dk's byte for byte
STEPS['build1'] = dict(STEPS['data1dk'], nostock=True, veneers='veneers.S', pin_place='maps/data1dk.place',
                       pin_keeps='maps/data1dk.keeps')
# build2: chip1 built without the stock image (same rules as build1, chip1's placement)
STEPS['build2'] = dict(STEPS['chip1'], nostock=True, veneers='veneers.S', pin_place='maps/chip1.place',
                       pin_keeps='maps/chip1.keeps')
# build3: chip2 built without the stock image (same rules, chip2's placement)
STEPS['build3'] = dict(STEPS['chip2'], nostock=True, veneers='veneers.S', pin_place='maps/chip2.place',
                       pin_keeps='maps/chip2.keeps')
# src1: chip2 with the 16 calls by stock address made direct
STEPS['src1'] = dict(STEPS['chip2'], defs=['-DOS_FW_RELEASE=0x0702F026'] + STEPS['chip2']['defs'][1:])
# build4: src1 without the stock image (src1's placement)
STEPS['build4'] = dict(STEPS['src1'], nostock=True, veneers='veneers.S', pin_place='maps/src1.place',
                       pin_keeps='maps/src1.keeps')
# src2: src1 with the 37 remaining calls by stock address made direct
STEPS['src2'] = dict(STEPS['src1'], defs=['-DOS_FW_RELEASE=0x0702F027'] + STEPS['src1']['defs'][1:])
# build5: src2 without the stock image (src2's placement)
STEPS['build5'] = dict(STEPS['src2'], nostock=True, veneers='veneers.S', pin_place='maps/src2.place',
                       pin_keeps='maps/src2.keeps')
# null1: null frames of the host sent with four zero bytes instead of dropped (tools/nullframe.py)
STEPS['null1'] = dict(STEPS['src2'], defs=['-DOS_FW_RELEASE=0x0702F028'] + STEPS['src2']['defs'][1:] + ['-DOS_HOST_NULL'])
# build6: null1 without the stock image (null1's placement)
STEPS['build6'] = dict(STEPS['null1'], nostock=True, veneers='veneers.S', pin_place='maps/null1.place',
                       pin_keeps='maps/null1.keeps')
# gtk3: the group key of a mesh peer in a key slot that the firmware chooses, not the driver (tools/test_keyslots.py)
STEPS['gtk3'] = dict(STEPS['null1'], defs=['-DOS_FW_RELEASE=0x0702F029'] + STEPS['null1']['defs'][1:] + ['-DOS_MESH_RXGTK_SLOT'])
# build7: gtk3 without the stock image (gtk3's placement)
STEPS['build7'] = dict(STEPS['gtk3'], nostock=True, veneers='veneers.S', pin_place='maps/gtk3.place',
                       pin_keeps='maps/gtk3.keeps')
# hcr1: the frames that the host has encrypted itself go out as they are (tools/test_hostcrypt.py)
STEPS['hcr1'] = dict(STEPS['gtk3'], defs=['-DOS_FW_RELEASE=0x0702F02A'] + STEPS['gtk3']['defs'][1:] + ['-DOS_HOST_CRYPTED'])
# build8: hcr1 without the stock image (hcr1's placement)
STEPS['build8'] = dict(STEPS['hcr1'], nostock=True, veneers='veneers.S', pin_place='maps/hcr1.place',
                       pin_keeps='maps/hcr1.keeps')
# vhm1: an 802.11ac station is only sent the HT and legacy rates that the host has left it (tools/test_ratemask.py)
STEPS['vhm1'] = dict(STEPS['hcr1'], defs=['-DOS_FW_RELEASE=0x0702F02B'] + STEPS['hcr1']['defs'][1:] + ['-DOS_VHT_MASK'])
# build9: vhm1 without the stock image (vhm1's placement)
STEPS['build9'] = dict(STEPS['vhm1'], nostock=True, veneers='veneers.S', pin_place='maps/vhm1.place',
                       pin_keeps='maps/vhm1.keeps')
# baq1: the queue of a closed A-MPDU session is given back in 40 to 80 ms, not in 1 to 2 s (tools/test_giveback.py)
STEPS['baq1'] = dict(STEPS['vhm1'], defs=['-DOS_FW_RELEASE=0x0702F02C'] + STEPS['vhm1']['defs'][1:] + ['-DOS_BA_BACK'])
# build10: baq1 without the stock image (baq1's placement)
STEPS['build10'] = dict(STEPS['baq1'], nostock=True, veneers='veneers.S', pin_place='maps/baq1.place',
                        pin_keeps='maps/baq1.keeps')
# sgi1: no short guard interval toward an 802.11ac station that does not take it (tools/test_guard.py)
STEPS['sgi1'] = dict(STEPS['baq1'], defs=['-DOS_FW_RELEASE=0x0702F02D'] + STEPS['baq1']['defs'][1:] + ['-DOS_VHT_SGI'])
# build11: sgi1 without the stock image (sgi1's placement)
STEPS['build11'] = dict(STEPS['sgi1'], nostock=True, veneers='veneers.S', pin_place='maps/sgi1.place',
                        pin_keeps='maps/sgi1.keeps')
# sba1: from sgi1: the firmware sends the lost frames of two A-MPDU sessions again, when the host asks for it
# (os/softba.c, tools/test_softretry.py); 0x2E to 0x51 were images of the bench
STEPS['sba1'] = dict(STEPS['sgi1'], defs=['-DOS_FW_RELEASE=0x0702F05F'] + STEPS['sgi1']['defs'][1:] + ['-DOS_SOFTBA'],
                     auto=STEPS['sgi1']['auto'] + ['softba.c'],
                     data_dead=STEPS['sgi1'].get('data_dead', []) + [(0x1979C, 0x197CC, 'A-MPDU limits in frames; os/softba.c softba_room')])
# build14: sba1 without the stock image (sba1's placement)
STEPS['build14'] = dict(STEPS['sba1'], nostock=True, veneers='veneers.S', pin_place='maps/sba1.place',
                        pin_keeps='maps/sba1.keeps')

STEPS['leaf23m'] = dict(STEPS['leaf22'], auto=STEPS['leaf22']['auto'] + ['rate_word.c'],
                        entries=STEPS['leaf22']['entries'] + [
                            (0x7F7A, 'peer_q_unlink'), (0x1302C, 'rt_cap_ok'),
                            (0xF2D4, 'rt_mgmt_word')],
                        free=STEPS['leaf22']['free'][:-2] + ['f_7f7ae', 'f_1302ce', 'f_f2d4e', 'append2', 'append'])
STEPS['leaf23e'] = dict(STEPS['leaf22'], auto=STEPS['leaf22']['auto'] + ['rtos3.c'],
                        entries=STEPS['leaf22']['entries'] + [(0x622, 'rtos_ev_register')],
                        free=STEPS['leaf22']['free'][:-2] + ['f_622e', 'append2', 'append'])

def _l22(ent, reg):                               # bisection of leaf22
    return dict(STEPS['leaf21'], auto=STEPS['leaf21']['auto'] + ['rtos2.c'],
                entries=STEPS['leaf21']['entries'] + [ent],
                free=STEPS['leaf21']['free'][:-1] + [reg, 'append'])
STEPS['leaf22a'] = _l22((0x622, 'rtos_ev_register'), 'f_622e')
STEPS['leaf22b'] = _l22((0x69E, 'rtos_thread_create'), 'f_69ee')
STEPS['leaf22c'] = _l22((0xA66, 'rtos_timer_register'), 'f_a66e')
STEPS['leaf22d'] = _l22((0xAAE, 'rtos_timer_start'), 'f_aaee')

def _l7(names, regs):                             # bisection of leaf7
    ents = [e for e in LEAF7_ENTRIES if e[1] in names]
    return dict(STEPS['leaf6'], entries=STEPS['leaf6']['entries'] + ents,
                free=STEPS['leaf6']['free'][:-1] + regs + ['append'])
STEPS['leaf7a'] = _l7(('mac_cw_init', 'mac_3set'), ['f_10296e'])
STEPS['leaf7b'] = _l7(('mac_pre_timing',), ['f_f1f8e'])
STEPS['leaf7c'] = _l7(('rt_kbps',), ['f_1320ee'])
STEPS['leaf7p'] = _l7(('mac_cw_init', 'mac_3set'), [])          # redirects only, no new region

STEPS['snapb'] = dict(STEPS['boot'], auto=STEPS['boot']['auto'] + ['snap.c', 'statedump.c'],
                      calls=[(0xE2E2, 0x11F7E, 'rf_orch_snap')] + STEPS['boot']['calls'][1:])


# Stable placement: a step is built with every unit pinned where its parent (an on-air
# validated step, map in maps/) put it; only new code takes new room.  Re-shuffling the
# holes woke latent placement bugs twice (0x8050, then an intermittent BssStart hang).
STEP_PARENT = {'sba1': 'sgi1', 'build14': 'sba1', 'sgi1': 'baq1', 'build11': 'sgi1', 'baq1': 'vhm1', 'build10': 'baq1', 'vhm1': 'hcr1', 'build9': 'vhm1', 'hcr1': 'gtk3', 'build8': 'hcr1', 'gtk3': 'null1', 'build7': 'gtk3', 'null1': 'src2', 'build6': 'null1', 'src2': 'src1', 'build5': 'src2', 'src1': 'chip2', 'build4': 'src1', 'build3': 'chip2', 'chip2': 'chip1', 'build2': 'chip1', 'chip1': 'data1dk', 'build1': 'data1dk', 'data1dk': 'data1dj', 'data1dj': 'data1dg', 'data1dg': 'data1df', 'data1df': 'data1de', 'data1de': 'data1dd', 'data1dd': 'data1db', 'data1db': 'own2', 'own2': 'data1c2', 'data1c2': 'data1c1', 'data1c1': 'data1c0', 'data1c0': 'data1b', 'data1b': 'data1a', 'data1a': 'own1', 'own1': 'start1d', 'start1d': 'start1c', 'start1c': 'start1b', 'start1b': 'start1a', 'start1a': 'scrub1', 'scrub1': 'ra5', 'ra5': 'ra4', 'ra4': 'ra3', 'ra3': 'ra2', 'ra2': 'ra1', 'ra1': 'rxpn1', 'rxpn1': 'txs2', 'txs2': 'gtk2', 'leaf14': 'leaf13', 'leaf15': 'leaf14', 'leaf16': 'leaf15', 'leaf17': 'leaf16', 'leaf18': 'leaf17', 'leaf19': 'leaf18', 'leaf20': 'leaf19', 'leaf21': 'leaf20', 'leaf22': 'leaf21', 'leaf23': 'leaf22', 'leaf24': 'leaf23', 'leaf25': 'leaf24', 'leaf26': 'leaf25', 'leaf27': 'leaf26', 'leaf28': 'leaf27', 'leaf29': 'leaf28', 'leaf30': 'leaf29', 'leaf31': 'leaf30', 'leaf32': 'leaf31', 'leaf33': 'leaf32', 'leaf34': 'leaf33', 'leaf35': 'leaf34', 'leaf36': 'leaf35', 'leaf37': 'leaf36', 'leaf38': 'leaf37', 'leaf39': 'leaf38', 'leaf40': 'leaf39', 'leaf41': 'leaf40', 'leaf42': 'leaf41', 'leaf43': 'leaf42', 'leaf44': 'leaf43', 'leaf45': 'leaf44', 'leaf46': 'leaf45', 'leaf47': 'leaf46', 'leaf48': 'leaf47', 'leaf49': 'leaf48', 'leaf50': 'leaf49', 'bcn1': 'leaf50', 'bcn2': 'bcn1', 'txs1': 'bcn2', 'ps1': 'txs1', 'mesh1': 'ps1', 'mesh2': 'mesh1', 'mesh3': 'mesh2', 'rxflag1': 'mesh3', 'gtk1': 'rxflag1', 'gtk2': 'gtk1', 'leaf38a': 'leaf37', 'leaf38b': 'leaf37', 'leaf29a': 'leaf28', 'leaf29b': 'leaf28', 'leaf23m': 'leaf22', 'leaf23e': 'leaf22', 'leaf22a': 'leaf21', 'leaf22b': 'leaf21', 'leaf22c': 'leaf21', 'leaf22d': 'leaf21'}
PIN_MAP = None
PIN_PLACE = None                # maps/<step>.place: placement by (object, section)
NOSTOCK = False                 # build1: no stock image read (step key 'nostock')
ENTRY_SIGS = {}                 # addr -> stock signature, from private/entry_sigs.txt (stock-image builds only)
IMAGE_END = 0x1BE60            # end of the base blocks (initialised data area)


def anchor(obj, sec):
    """name of the symbol at offset 0 of an anonymous section (.text of an asm module),
    so that the section can be pinned by that symbol's address"""
    t = subprocess.run(['arm-none-eabi-objdump', '-t', obj], capture_output=True, text=True).stdout
    for l in t.splitlines():
        p = l.split()
        if len(p) >= 5 and p[0] == '00000000' and sec in p and not p[-1].startswith('.') and \
                p[-1] != sec and ('F' in p or 'g' in p or 'l' in p):
            return p[-1]
    return ''


def split_free(free, keeps):
    """cut the free regions around the stock bytes in keeps (spans that live
    code still branches into); new sub-regions are registered in REGIONS."""
    out = []
    for k in free:
        if k in ('append', 'append2'):
            out.append(k)
            continue
        lo, hi = REGIONS[k]
        segs, cur = [], lo
        for a, b in keeps:
            if lo <= a < hi or lo < b <= hi:
                segs.append((cur, max(cur, a)))
                cur = max(cur, (b + 3) & ~3)     # never move back: keeps may nest
        segs.append((cur, hi))
        segs = [(a, b) for a, b in segs if b - a >= 8]
        if len(segs) == 1 and segs[0] == (lo, hi):
            out.append(k)
            continue
        for i, seg in enumerate(segs):
            REGIONS[f'{k}.{i}'] = seg
            out.append(f'{k}.{i}')
    return out


def keepout_hit(a, size):
    """the first KEEPOUT word that [a, a + size) overlaps, or None"""
    return next((w for w in KEEPOUT if a < w + 4 and w < a + size), None)


def build(place, auto=(), free=()):
    """place: {region: [modules]} (whole objects, in order);
    auto: modules whose sections (one per C function with -ffunction-sections)
    are spread first-fit-decreasing over the room left in the regions `free`."""
    with tempfile.TemporaryDirectory() as d:
        objs, ins = [], {r: [] for r in list(place) + list(free)}
        used = {r: 0 for r in ins}

        def obj_of(m):
            o = os.path.join(d, m + '.o')
            if not os.path.exists(o):
                build_obj(os.path.join(HERE, 'os', m), o)
                objs.append(o)
            return o
        for reg, mods in place.items():
            for m in mods:
                o = obj_of(m)
                for name, size, al in sections(o):
                    st0 = REGIONS[reg][0]
                    used[reg] = (st0 + used[reg] + al - 1) // al * al - st0 + size
                ins[reg].append(f'{os.path.basename(o)}(.text .text.* .rodata .rodata.*)')
        units, dsec = [], {}
        for m in auto:
            o = obj_of(m)
            units += [(size, al, name, o) for name, size, al in sections(o)]
            dsec[o] = data_sections(o)
        ro_app = os.environ.get('OS_RODATA_APPEND') and 'append' in free    # bisection aid
        order = sorted(units, reverse=True)
        if os.environ.get('OS_DATA_NOAPPEND'):      # experiment (made things worse on air, mode B)
            order.sort(key=lambda u: u[2] not in dsec.get(u[3], ()))
        if os.environ.get('OS_RODATA_NOAPPEND'):      # data first, so it gets the ITCM holes
            order.sort(key=lambda u: not u[2].startswith('.rodata'))
        pos = {r: [] for r in ins}                     # OS_PREFER: (abs, entry) placed at fixed spots
        pin = os.environ.get('OS_PREFER') or PIN_MAP
        if pin:                                        # keep the placement of a validated step
            pref = {l.split()[1]: int(l.split()[0], 16) for l in open(pin)}
            gaps = {r: [(REGIONS[r][0] + used[r], REGIONS[r][1])] for r in free}
            def carve(r, a, size):
                for i, (lo, hi) in enumerate(gaps[r]):
                    if lo <= a and a + size <= hi:
                        gaps[r][i:i + 1] = [g for g in ((lo, a), (a + size, hi)) if g[1] > g[0]]
                        return True
                return False
            for r in free:                             # the words the chip rewrites stay empty
                for w in KEEPOUT:
                    carve(r, w, 4)
            rest = []
            exact = {}                                 # PIN_PLACE: (object, section) -> address,
            if PIN_PLACE:                              # unambiguous where two statics share a name
                for l in open(PIN_PLACE):
                    a_, e_ = l.split(None, 1)
                    exact[e_.strip()] = int(a_, 16)
            for u in order:
                size, al, name, o = u
                a = exact.get(f'{os.path.basename(o)}({name})')
                if a is None:
                    a = pref.get(name.split('.', 2)[2] if name.count('.') >= 2 else anchor(o, name))
                r = next((r for r in free if a is not None and a % al == 0 and carve(r, a, size)), None)
                if r:
                    pos[r].append((a, f'{os.path.basename(o)}({name})'))
                else:
                    rest.append(u)
            if rest and NOSTOCK:
                raise SystemExit('nostock: not in the pinned map: ' + ', '.join(n for _, _, n, _ in rest[:8]))
            for size, al, name, o in rest:
                for r in free:
                    hit = next(((lo + al - 1) // al * al for lo, hi in gaps[r]
                                if (lo + al - 1) // al * al + size <= hi), None)
                    if hit is not None and carve(r, hit, size):
                        pos[r].append((hit, f'{os.path.basename(o)}({name})'))
                        break
                else:
                    raise SystemExit(f"prefer placement: no room for {name}")
            order = []
            print('prefer: moved', [n for _, _, n, _ in rest])
        for size, al, name, o in order:
            regs_ = free
            if name in dsec.get(o, ()) and os.environ.get('OS_DATA_NOAPPEND'):
                regs_ = [r for r in free if r != 'append']     # data view of the append = run-time RAM
            if name.startswith('.rodata'):
                if ro_app:
                    regs_ = ['append']
                elif os.environ.get('OS_RODATA_NOAPPEND'):
                    regs_ = [r for r in free if r != 'append']
            for reg in regs_:
                start, end = REGIONS[reg]
                at = (start + used[reg] + al - 1) // al * al - start   # absolute alignment
                k = keepout_hit(start + at, size)
                while k is not None:                    # step over a word the chip rewrites
                    at = (k + 4 + al - 1) // al * al - start
                    k = keepout_hit(start + at, size)
                if start + at + size <= end:
                    # the linker packs the units: tell it about a word that was stepped over
                    hole = f'. = 0x{at:x}; ' if keepout_hit(start + used[reg], at - used[reg]) is not None else ''
                    used[reg] = at + size
                    ins[reg].append(f'{hole}{os.path.basename(o)}({name})')
                    break
            else:
                raise SystemExit(f"auto placement: no room for {name} ({size} B) of {o}")
        if os.environ.get('OS_PLACE_OUT'):              # every auto-placed unit, by object
            with open(os.environ['OS_PLACE_OUT'], 'w') as f:
                for reg in pos:
                    for a, e in sorted(pos[reg]):
                        f.write(f'{a:08x} {e}\n')
        lds = ['SECTIONS {']
        for reg, lst in ins.items():
            lst = lst + [f'. = 0x{a - REGIONS[reg][0]:x}; {e}' for a, e in sorted(pos[reg])]
            if lst:
                lds.append(f'  .{reg} 0x{REGIONS[reg][0]:x} : {{ {" ".join(lst)} }}')
        if any('.bss' in l_ for o_ in objs for l_ in subprocess.run(['arm-none-eabi-objdump', '-h', o_], check=True, capture_output=True,
                                                                    text=True, cwd=d).stdout.splitlines()
               if len(l_.split()) > 2 and l_.split()[1].startswith('.bss.')):
            # our own variables (softba.c): after the code, not where the ROM kernel writes; os/boot.c clears them
            lds.append('  .bss ADDR(.append2) + SIZEOF(.append2) (NOLOAD) : { . = ALIGN(4); os_bss = .; *(.bss .bss.*); . = ALIGN(4); '
                       'os_bss_end = .; }')
            lds.append(f'  ASSERT(os_bss_end <= 0x{SQINIT_SRC:x}, "no room for .bss")')
        lds.append('  /DISCARD/ : { *(.ARM.attributes) *(.comment) }\n}')
        ld = os.path.join(d, 'os.ld')
        open(ld, 'w').write('\n'.join(lds))
        if os.environ.get('OS_LDDUMP'):
            open(os.environ['OS_LDDUMP'], 'w').write('\n'.join(lds))
        e = os.path.join(d, 'os.elf')
        subprocess.run(['arm-none-eabi-ld', '-e', '0', '-T', ld, '-o', e] + [os.path.basename(o) for o in objs],
                       check=True, cwd=d)
        nm = subprocess.run(['arm-none-eabi-nm', e], check=True,
                            capture_output=True, text=True).stdout
        syms = {l.split()[2]: int(l.split()[0], 16) for l in nm.splitlines()
                if len(l.split()) == 3}
        if KEEPOUT:                            # by construction, checked on the linked symbols
            for l in subprocess.run(['arm-none-eabi-nm', '-S', e], check=True, capture_output=True,
                                    text=True).stdout.splitlines():
                f_ = l.split()
                if len(f_) == 4 and keepout_hit(int(f_[0], 16), int(f_[1], 16)) is not None:
                    raise SystemExit(f'keepout: {f_[3]} at 0x{int(f_[0], 16):x} covers a word the chip rewrites')
        if os.environ.get('OS_MAP'):
            with open(os.environ['OS_MAP'], 'w') as f:
                for k, v in sorted(syms.items(), key=lambda x: x[1]):
                    f.write(f'{v:08x} {k}\n')
        out = {}
        for reg, lst in ins.items():
            if not lst and not pos[reg]:
                continue
            b = os.path.join(d, reg + '.bin')
            subprocess.run(['arm-none-eabi-objcopy', '-O', 'binary', '-j', '.' + reg, e, b],
                           check=True)
            out[reg] = open(b, 'rb').read()
        global LINKED_BRANCHES                 # direct branches of the linked open code, decoded
        LINKED_BRANCHES = elf_branches(e)      # with the ELF mapping symbols (no literal pools)
        return out, syms


LINKED_BRANCHES = []
BRANCH_MN = re.compile(r'^(b|bl|blx|b\.n|b\.w|cbz|cbnz|b(eq|ne|cs|hs|cc|lo|mi|pl|vs|vc|hi|ls|ge|lt|gt|le)(\.n|\.w)?)$')


def elf_branches(elf):
    """[(site, target)] of the direct branches objdump -d finds in a linked ELF: the ARM mapping
    symbols keep literal pools out of the instruction stream."""
    out = []
    dis = subprocess.run(['arm-none-eabi-objdump', '-d', elf], check=True, capture_output=True, text=True).stdout
    for line in dis.splitlines():
        f = line.split('\t')
        if len(f) < 4 or not f[0].strip().endswith(':'):
            continue
        mn, ops = f[2].strip(), f[3].split('<')[0].replace(' ', '')
        if BRANCH_MN.match(mn):
            tgt = ops.split(',')[-1]
            if re.fullmatch(r'[0-9a-f]+', tgt):
                out.append((int(f[0].strip()[:-1], 16), int(tgt, 16)))
    return out


SCRATCH = ('r0', 'r1', 'r2', 'r3', 'ip')


def stock_writes(img, entry, limit=96):
    """registers among r0-r3/ip a stock leaf helper writes (static, from its
    entry to its last return).  armcc allocates registers inter-procedurally:
    stock callers keep live values in the scratch registers a leaf callee does
    not touch (0x16488 keeps r3 across bl 0x1643E), so a redirected helper
    must preserve them too."""
    import re as _re
    code = bytes(img[entry:entry + 2 * limit])
    with tempfile.NamedTemporaryFile(suffix='.bin') as tf:
        tf.write(code)
        tf.flush()
        r = subprocess.run(['arm-none-eabi-objdump', '-D', '-b', 'binary', '-marm', '-Mforce-thumb',
                            f'--adjust-vma=0x{entry:x}', tf.name],
                           capture_output=True, check=True).stdout.decode()
    w, seen_ret, far = set(), False, entry
    saved = None                               # scratch regs the prologue pushes and the epilogue pops back
    for l in r.splitlines():
        m0 = _re.match(r'\s*([0-9a-f]+):\s+(?:[0-9a-f]{4}\s?){1,2}\s+(\S+)\s*(.*)', l)
        if not m0:
            continue
        if int(m0.group(1), 16) == entry and m0.group(2).startswith(('push', 'stmdb')) and \
                (m0.group(2).startswith('push') or 'sp!' in m0.group(3)):
            saved = set(_re.findall(r'\b(r[0-3]|ip)\b', m0.group(3).split('{', 1)[-1]))
        break
    for l in r.splitlines():
        m = _re.match(r'\s*([0-9a-f]+):\s+(?:[0-9a-f]{4}\s?){1,2}\s+(\S+)\s*(.*)', l)
        if not m:
            continue
        a, mn, args = int(m.group(1), 16), m.group(2), m.group(3).split(';')[0].split('@')[0]
        if seen_ret and a > far:
            break                              # past the last return reachable by a branch
        t = _re.search(r'0x([0-9a-f]+)', args) if mn.startswith(('b', 'cb')) else None
        if mn.startswith(('bl', 'blx')) and not mn.startswith('bls'):
            return set(SCRATCH)
        if t and mn not in ('bl', 'blx'):
            far = max(far, int(t.group(1), 16))
        regs = _re.findall(r'\b(r[0-3]|ip|r12)\b', args)
        regs = ['ip' if x == 'r12' else x for x in regs]
        if mn.startswith(('pop', 'ldm')):
            popped = set(_re.findall(r'\b(r[0-3]|ip)\b', args.split('{', 1)[-1]))
            if 'pc' in args:
                seen_ret = True
                if saved:                      # restored on return: preserved for the caller
                    popped -= saved
            w |= popped
        elif mn.startswith(('str', 'cmp', 'cmn', 'tst', 'teq', 'cb', 'push', 'stm', 'b', 'it', 'nop')):
            if mn.startswith('bx'):
                seen_ret = True
        elif mn.startswith('ldrd'):
            w |= set(regs[:2])
        elif regs:
            w.add(regs[0])
        if '!' in args and '[' in args:
            w |= set(_re.findall(r'\[(r[0-3]|ip)', args))
    if saved:
        w -= saved
    return w


# entry-redirected functions taking arguments on the stack (AAPCS args 5..): their veneer
# must copy them below its own saves - the plain push/bl/pop shifted them, so the open
# function read the veneer's saved registers instead (hung the boot with 0x622/0x69E;
# wrong 5th argument since leaf9 / leaf11 for pwr_tbl_for / hwc_tkip_tx)
# entry-redirected functions in ARM state (C library): an 8-byte 'ldr pc, [pc, #-4]; .word
# sym|1' stub (interworking load) instead of a Thumb b.w; no veneer (AAPCS-clobber routines)
ARM_ENTRIES = {'os_aeabi_memcpy', 'os_aeabi_memset', 'os_aeabi_memclr', 'os_ldivmod', 'os_dsb'}

STACK_ARGS = {'pwr_interp': 1, 'cal_w_get': 1, 'cal_h2_get': 2, 'cal_h3_get': 1, 'ch_bracket': 3, 'pwr_cal': 3, 'pwr_entry': 2, 'pwr_tbl_for': 1, 'hwc_tkip_tx': 1, 'dfs_pri_match': 1, 'rtos_ev_register': 1,
              'rtos_thread_create': 2, 'bd_a0': 1, 'tx_desc_post': 2, 'hwc_ccmp_rx_dma': 1, 'tx_hw_submit': 1, 'null_send': 3, 'ps_enqueue': 1, 'dma_xfer': 1, 'ps_deliver': 4, 'tx_from_host': 1, 'rate_word': 1}


def veneers(img, entries):
    """os/gen_veneers.S: ve_<sym> preserving what the stock helper preserved"""
    lines = ['    .syntax unified', '    .arch armv6t2', '    .thumb', '    .text']
    target = {}
    keeps_ = {}                                  # one veneer per symbol: a register is kept
    for entry, sym in entries:                # if any of its stock entries preserved it
        if sym not in ARM_ENTRIES:
            w = stock_writes(img, entry)
            keeps_.setdefault(sym, set()).update(x for x in SCRATCH if x not in w)
    done_ = set()
    for entry, sym in entries:
        if sym in ARM_ENTRIES:
            target[sym] = sym
            continue
        if sym in done_:
            continue
        done_.add(sym)
        keep = [x for x in SCRATCH if x in keeps_[sym]]
        if not keep:
            target[sym] = sym
            continue
        lst = ', '.join(keep + ['lr'])
        n = STACK_ARGS.get(sym, 0)
        body = [f'    push {{{lst}}}']
        if n:                                    # re-push the caller's stack arguments
            saved = 4 * (len(keep) + 1)
            body.append(f'    sub sp, #{4 * n}')
            for j in range(n):
                body += [f'    ldr ip, [sp, #{4 * n + saved + 4 * j}]', f'    str ip, [sp, #{4 * j}]']
        body.append(f'    bl {sym}')
        if n:
            body.append(f'    add sp, #{4 * n}')
        body.append(f'    pop {{{lst.replace("lr", "pc")}}}')
        lines += [f'    .section .text.ve_{sym},"ax",%progbits', '    .align 1',
                  f'    .global ve_{sym}', '    .thumb_func', f've_{sym}:'] + body
        target[sym] = 've_' + sym
        print(f"veneer ve_{sym}: preserves {', '.join(keep)}")
    open(os.path.join(HERE, 'os', 'gen_veneers.S'), 'w').write('\n'.join(lines) + '\n')
    return target


SCRUB_AREA = (0x200, 0x18690)   # after the boot ROM's plaintext, up to the initialised data
TRAP = b'\xfe\xde'              # Thumb udf #0xfe, never 0: an all-zero block is skipped by the boot ROM


def scrub(fw, stock_img, protect, area=SCRUB_AREA):
    """overwrite with TRAP every code-area byte still equal to stock outside protect
    ([lo, hi) spans of open code, entry stubs, call sites); returns the scrubbed spans."""
    img = itcm_image(bytes(fw))
    lo, hi = area
    if os.environ.get('OS_SCRUB_RANGE'):         # bisection aid: scrub only [lo, hi)
        lo, hi = (int(x, 16) for x in os.environ['OS_SCRUB_RANGE'].split('-'))
    keep = bytearray(area[1])
    for a, b in protect:
        a, b = max(a, 0), min(b, area[1])
        keep[a:b] = b'\x01' * max(0, b - a)
    spans, i = [], lo
    while i < hi:
        if keep[i] or img[i] != stock_img[i]:
            i += 1
            continue
        j = i
        while j < hi and not keep[j] and img[j] == stock_img[j]:
            j += 1
        spans.append((i, j))
        i = j
    inblk = {0: PLAIN}                         # the plaintext block, then the data blocks
    for off, base, length in blocks(fw):
        inblk[base] = base + length - 4
    for a, b in spans:
        for blo, bhi in inblk.items():          # only bytes the download carries
            x, y = max(a, blo), min(b, bhi)
            if x < y:
                write_itcm(fw, x, bytes(TRAP[k & 1] for k in range(x, y)))
    return spans


def scrub_refs(fw, spans, area=SCRUB_AREA):
    """32-bit words of the image (code literals, data tables) that point into scrubbed
    bytes: either a reference the inventory missed or an instruction pair that looks
    like one - the build prints them, the on-air test decides."""
    img = itcm_image(bytes(fw))
    hit = bytearray(area[1])
    for a, b in spans:
        hit[a:b] = b'\x01' * (b - a)
    refs = []
    for o in range(0, 0x3B000 - 3, 4):
        v = struct.unpack_from('<I', img, o)[0] & ~1
        if area[0] <= v < area[1] and hit[v] and not hit[o if o < area[1] else 0]:
            refs.append((o, v))
    return refs


def veneer_targets(path, entries):
    """vt of a committed veneer file: ve_<sym> where the file defines it"""
    have = set(re.findall(r'^ve_(\w+):', open(path).read(), re.M))
    return {s_: ('ve_' + s_ if s_ in have else s_) for _, s_ in entries}


def main():
    src, out, step = sys.argv[1], sys.argv[2], sys.argv[3]
    global PIN_MAP, NOSTOCK, write_itcm, patch_block
    par = os.path.join(HERE, 'maps', STEP_PARENT.get(step, '') + '.map')
    if step in STEP_PARENT and os.path.exists(par) and not os.environ.get('OS_NOPIN'):
        PIN_MAP = par
        print(f"pinned to maps/{STEP_PARENT[step]}.map")
    cfg = dict(STEPS[step])
    if cfg.get('defs'):                       # per-step compile-time options (feature steps)
        os.environ['OS_DEFS'] = (os.environ.get('OS_DEFS', '') + ' ' + ' '.join(cfg['defs'])).strip()
    freed = [REGIONS[k] for k in list(cfg['place']) + list(cfg.get('free', ())) if k not in ('append', 'append2')]
    dropped = [c for c in cfg['calls'] if any(lo <= c[0] < hi for lo, hi in freed)]
    if dropped:                              # call sites inside freed code are dead: never patch them
        cfg['calls'] = [c for c in cfg['calls'] if c not in dropped]
        print('dropped dead call-site retargets: ' + ', '.join(f'0x{c[0]:X} ({c[2]})' for c in dropped))
    NOSTOCK = bool(cfg.get('nostock'))
    if not NOSTOCK:                           # the stock signatures live in a private control file
        sigs = os.path.join(HERE, 'private', 'entry_sigs.txt')
        if not os.path.exists(sigs):
            raise SystemExit('private/entry_sigs.txt is missing: a build from the stock image checks the stock '
                             'signatures it holds (nostock steps do not need it)')
        for l in open(sigs):
            if l.strip() and not l.startswith('#'):
                a_, g_, _ = l.split()
                ENTRY_SIGS[int(a_, 16)] = g_
    if cfg.get('keepout'):
        global KEEPOUT
        KEEPOUT = tuple(cfg['keepout'])
    if cfg.get('pin_place'):
        global PIN_PLACE
        PIN_PLACE = os.path.join(HERE, cfg['pin_place'])
    cover = bytearray(0x40000)                # nostock: every byte the build writes
    if NOSTOCK:                               # build1: no stock input; the frame by the format's
        assert src == '-', 'nostock step: give - as the input image'   # rules, all trap
        fw = bytearray(make_frame(TRAP * (IMAGE_END // 2), IMAGE_END))
        stock_img, asm = None, None
        _w, _p = write_itcm, patch_block

        def write_itcm(fw_, a, d, *x, **k):
            cover[a:a + len(d)] = b'\x01' * len(d)
            return _w(fw_, a, d, *x, **k)

        def patch_block(fw_, foff, doff, d):
            a = struct.unpack_from('<I', fw_, foff + 4)[0] + doff
            cover[a:a + len(d)] = b'\x01' * len(d)
            return _p(fw_, foff, doff, d)
        print('nostock: frame built by rule, stock checks skipped (entry signatures, scrub, '
              'dtcm stub guard, stock literal scan, dead / literal-reader analysis)')
    else:
        fw = bytearray(open(src, 'rb').read())
        stock_img = itcm_image(bytes(fw))
    asm = None if NOSTOCK else (open(os.path.join(HERE, 'work', 'all.asm')).read()
                                if os.path.exists(os.path.join(HERE, 'work', 'all.asm')) else None)
    if asm:
        img = itcm_image(fw)
        retargeted = {s for s, _, _ in cfg['calls']}
        overwritten = [REGIONS[k] for k in list(cfg['place']) + list(cfg.get('free', ()))
                       if k not in ('append', 'append2')]
        for f in cfg['dead']:
            bad = []
            for why in dead_report(img, asm, f):
                site = int(why.split('0x')[-1], 16)
                if why.startswith('branch') and (site in retargeted or
                        any(a <= site < b for a, b in overwritten) or
                        any(g <= site < g + 0x400 for g in cfg['dead'] if g != f)):
                    continue                 # caller is itself retargeted/dead
                bad.append(why)
            assert not bad, f"0x{f:X} not proven dead: {bad}"
        lit_keeps = []
        wr_ = [REGIONS[k] for k in list(cfg['place']) + list(cfg.get('free', ())) if k not in ('append', 'append2')]
        # dead functions left in place are trusted wholesale; a dead function whose body is
        # freed is only dead inside the freed bytes (its disassembled extent may run past them)
        dead_kept_ = {f for f in cfg['dead'] if not any(a <= f < b for a, b in wr_)}
        for k in list(cfg['place']) + list(cfg.get('free', ())):
            if k in ('append', 'append2'):
                continue
            lo, hi = REGIONS[k]
            # a reader is ignored only when its own site is overwritten: the disassembler's
            # function boundaries are not trusted (0x7C50, a root entry just past the freed
            # f_7bfe, reads 0x8050 in f_7fea but was attributed to dead 0x7BFE)
            rd = [r for r in literal_readers(asm, lo, hi, exclude=dead_kept_)
                  if not any(a <= r[0] < b for a, b in wr_)]
            if k in cfg.get('free', ()):     # free regions are cut around them
                lit_keeps += [(t & ~3, (t & ~3) + 4) for _, t, _ in rd]
                continue
            assert not rd, f"{k}: live code reads literals inside it: " + \
                ', '.join(f"0x{a:X}->0x{t:X}" for a, t, _ in rd[:6])
    free = list(cfg.get('free', ()))
    keeps = []
    if asm:
        keeps = inbound_keeps(asm, [REGIONS[k] for k in list(cfg['place']) + free
                                    if k not in ('append', 'append2')],
                              dead_kept_, {s for s, _, _ in cfg['calls']})   # see lit_keeps
        keeps = sorted(set(keeps) | set(lit_keeps))
        # the 4-byte entry stub of a redirected function stays out of free room (r_f78c
        # holds the entry of mac_300_b2: leaf29 placed sta_flag5 over it)
        keeps = sorted(set(keeps) | {(e, e + (8 if s in ARM_ENTRIES else 4)) for e, s in cfg['entries']})
        for t_ in filter(None, os.environ.get('OS_EXTRA_KEEPS', '').split(',')):   # bisection aid
            lo_, hi_ = (int(x, 16) for x in t_.split('-'))
            keeps = sorted(set(keeps) | {(lo_, hi_)})
        if os.environ.get('OS_SHOWKEEPS'):
            lo_, hi_ = (int(x, 16) for x in os.environ['OS_SHOWKEEPS'].split('-'))
            print('keeps in range:', [(hex(a), hex(b)) for a, b in keeps if a < hi_ and b > lo_])
        if os.environ.get('OS_KEEPS_OUT'):             # the cut of the free regions, for build1
            with open(os.environ['OS_KEEPS_OUT'], 'w') as f:
                f.writelines(f'{a:05x} {b:05x}\n' for a, b in keeps)
        free = split_free(free, keeps)
        segs_ = sorted(REGIONS[k] for k in free if k not in ('append', 'append2'))
        for (a1, b1), (a2, b2) in zip(segs_, segs_[1:]):
            assert b1 <= a2, f"free segments overlap: 0x{a1:X}-0x{b1:X} / 0x{a2:X}-0x{b2:X}"
        for a1, b1 in segs_:
            hit = [(x, y) for x, y in keeps if x < b1 and y > a1]
            assert not hit, f"free segment 0x{a1:X}-0x{b1:X} overlaps kept stock 0x{hit[0][0]:X}-0x{hit[0][1]:X}"
    if NOSTOCK and cfg.get('pin_keeps'):     # the same cut of the free regions as the stock build
        keeps = [tuple(int(x, 16) for x in l.split()) for l in open(os.path.join(HERE, cfg['pin_keeps']))]
        free = split_free(free, keeps)
    if cfg.get('veneers'):                   # committed veneer file (build1 and after)
        vt = veneer_targets(os.path.join(HERE, 'os', cfg['veneers']), cfg['entries'])
        auto = list(cfg.get('auto', ())) + [cfg['veneers']]
    else:
        vt = veneers(itcm_image(fw), cfg['entries']) if cfg['entries'] else {}
        auto = list(cfg.get('auto', ())) + (['gen_veneers.S'] if vt else [])
    stale = []                               # open code must never call into freed stock code
    for m_ in set(auto) | {f for v in cfg['place'].values() for f in v}:
        src_ = os.path.join(HERE, 'os', m_)
        if not os.path.exists(src_):
            continue
        for mm in re.finditer(r'(?:STOCK\(|SCALL\s+)0x([0-9A-Fa-f]+)', open(src_).read()):
            a_ = int(mm.group(1), 16) & ~1
            if any(lo <= a_ < hi for lo, hi in freed):
                stale.append(f'{m_}: 0x{a_:X}')
    fstarts = set()                          # function pointers too: (stock function start | 1) constants
    simg_ = itcm_image(bytes(fw))            # or odd constants the stock image itself stores as literals
    stock_lits = set() if NOSTOCK else {struct.unpack_from('<I', simg_, o)[0] for o in range(0, 0x1C000, 4)}
    if asm:
        fstarts = {int(x, 16) for x in re.findall(r'; ===== FUNC 0x([0-9A-F]+) ', asm)}
    for m_ in set(auto) | {f for v in cfg['place'].values() for f in v}:
        src_ = os.path.join(HERE, 'os', m_)
        if not os.path.exists(src_):
            continue
        for mm in re.finditer(r'0x([0-9A-Fa-f]{3,5})\b', open(src_).read()):
            v_ = int(mm.group(1), 16)
            if v_ & 1 and ((v_ & ~1) in fstarts or (v_ in stock_lits and (v_ & 0xFFF) != 0xFFF and v_ >= 0x200)) and \
                    any(lo <= (v_ & ~1) < hi for lo, hi in freed):
                stale.append(f'{m_}: function pointer 0x{v_:X}')
    assert not stale, 'open code calls freed stock code: ' + ', '.join(stale)
    try:
        code, syms = build(cfg['place'], auto, free)
    finally:
        if vt and not cfg.get('veneers'):
            os.remove(os.path.join(HERE, 'os', 'gen_veneers.S'))
    for reg, data in code.items():
        start, end = REGIONS[reg]
        assert start + len(data) <= end, f"{reg}: {len(data)} B > {end - start} B"
        print(f"{reg}: {len(data)} B at 0x{start:X} (room {end - start} B)")
        hit = [k for k in keeps if k[0] < start + len(data) and start < k[1]]
        assert not hit, f"{reg} overwrites stock code live code jumps into: " + \
            ', '.join(f"0x{a:X}-0x{b:X}" for a, b in hit)
    placed = [(REGIONS[r][0], REGIONS[r][0] + len(d)) for r, d in code.items() if r not in ('append', 'append2')]
    for a, sym in [(e, s) for e, s in cfg['entries']] + [(c, s) for c, _, s in cfg['calls']]:
        hit = [(lo, hi) for lo, hi in placed if a < hi and a + (8 if sym in ARM_ENTRIES else 4) > lo]
        assert not hit, f"redirect at 0x{a:X} ({sym}) overlaps placed code 0x{hit[0][0]:X}-0x{hit[0][1]:X}"
    arm_stubs = []
    img0_ = itcm_image(bytes(fw))
    for entry, sym in cfg['entries']:
        got = bytes(img0_[entry:entry + 4]).hex()   # ITCM view: an entry may straddle two blocks
        assert NOSTOCK or got == ENTRY_SIGS[entry], f"0x{entry:X}: {got} != {ENTRY_SIGS[entry]}"
        if sym in ARM_ENTRIES:
            assert entry % 4 == 0
            arm_stubs.append((entry, struct.pack('<II', 0xE51FF004, syms[sym] | 1)))
            continue
        _, boff, _, doff = find_block_for_addr(fw, entry)
        if doff + 4 <= 508:
            patch_block(fw, boff, doff, encode_branch(entry, syms[vt.get(sym, sym)]))
        else:
            arm_stubs.append((entry, encode_branch(entry, syms[vt.get(sym, sym)])))
    for site, tgt, sym in cfg['calls']:
        _, boff, _, doff = find_block_for_addr(fw, site)
        hw1, hw2 = struct.unpack_from('<HH', fw, boff + 16 + doff)
        assert bl_decode(hw1, hw2, site) == tgt
        patch_block(fw, boff, doff, bl_encode(site, syms[sym]))
    for reg, data in code.items():
        if reg not in ('append', 'append2'):
            write_itcm(fw, REGIONS[reg][0], data)
    for a_, stub_ in arm_stubs:
        write_itcm(fw, a_, stub_)
    if cfg.get('scrub'):
        protect = [(REGIONS[r][0], REGIONS[r][0] + len(d)) for r, d in code.items()
                   if r not in ('append', 'append2')]
        protect += [(e, e + (8 if s_ in ARM_ENTRIES else 4)) for e, s_ in cfg['entries']]
        protect += [(c, c + 4) for c, _, _ in cfg['calls']] + cfg.get('keep_stock', STARTUP_STOCK)
        if NOSTOCK:                          # nothing to scrub: every byte not written is trap
            lo_, hi_ = cfg.get('scrub_area', SCRUB_AREA)
            spans, i_ = [], lo_
            while i_ < hi_:
                if cover[i_]:
                    i_ += 1
                    continue
                j_ = i_
                while j_ < hi_ and not cover[j_]:
                    j_ += 1
                spans.append((i_, j_))
                i_ = j_
            print(f"nostock: {sum(b - a for a, b in spans)} B never written (trap) in {len(spans)} spans")
        else:
            spans = scrub(fw, stock_img, protect, cfg.get('scrub_area', SCRUB_AREA))
            print(f"scrub: {sum(b - a for a, b in spans)} B in {len(spans)} spans")
    if cfg.get('dtcm_data'):                          # in-place data from its committed source
        sys.path.insert(0, os.path.join(HERE, 'tools'))
        from sqinit_extract import load
        words = []
        base_, dd = load(os.path.join(HERE, cfg['dtcm_data']), syms, words)
        assert base_ == 0x18690 and base_ + len(dd) == 0x1AD14, (hex(base_), len(dd))
        # a symbolic word replaces a stock pointer to an entry stub that leads to that very symbol
        stubs_ = {e: syms[vt.get(s_, s_)] for e, s_ in cfg['entries'] if s_ not in ARM_ENTRIES}
        for a_, name in ([] if NOSTOCK else words):     # nostock: no stock pointer to compare
            old_ = struct.unpack_from('<I', stock_img, a_)[0] & ~1
            assert stubs_.get(old_) == syms[name], \
                f"dtcm_data 0x{a_:05X} &{name}: the stub at stock 0x{old_:X} does not lead to it"
        write_itcm(fw, base_, dd)
        print(f"dtcm_data: {len(dd)} B, {len(words)} symbolic words")
    for lo, hi, why in cfg.get('data_dead', ()):      # data without a consumer: zero, not trap
        write_itcm(fw, lo, bytes(hi - lo))
        print(f"data_dead: 0x{lo:05X}-0x{hi:05X} zeroed ({why})")
    blks = b''
    data = code.get('append', b'')
    if _PRE and data:
        data = b'\x00\xbf' * (_PRE // 2) + data
    if os.environ.get('OS_APPEND_PAD'):            # bisection aid: never-executed Thumb NOPs
        data = data + b'\x00\xbf' * (int(os.environ['OS_APPEND_PAD'], 0) // 2)
    for i in range(0, len(data), 508):
        blk = make_block(APPEND[0] + i, (data[i:i + 508] + b'\x00' * 508)[:508])
        assert crc32_mpeg2(blk[:16]) == 0 and crc32_mpeg2(blk[16:]) == 0
        blks += blk
    data = code.get('append2', b'')                 # second appended area, own blocks
    if cfg.get('sqinit'):                           # raw SQRAM init data at SQINIT_SRC (os/boot.c)
        sys.path.insert(0, os.path.join(HERE, 'tools'))
        from sqinit_extract import load
        base_, sq = load(os.path.join(HERE, cfg['sqinit']))
        assert base_ == 0xC0003000 and len(sq) == 0x1F2C, (hex(base_), len(sq))
        assert APPEND2[0] + len(data) <= SQINIT_SRC, f"append2 code reaches 0x{APPEND2[0] + len(data):X}"
        data = data + bytes(SQINIT_SRC - APPEND2[0] - len(data)) + sq
        assert APPEND2[0] + len(data) <= APPEND2[1]
    for i in range(0, len(data), 508):
        blk = make_block(APPEND2[0] + i, (data[i:i + 508] + b'\x00' * 508)[:508])
        assert crc32_mpeg2(blk[:16]) == 0 and crc32_mpeg2(blk[16:]) == 0
        blks += blk
    open(out, 'wb').write(bytes(fw[:-16]) + blks + bytes(fw[-16:]))
    if cfg.get('scrub'):                         # whole image, appended code included
        final = bytes(fw[:-16]) + blks + bytes(fw[-16:])
        for o, v in scrub_refs(final, spans, cfg.get('scrub_area', SCRUB_AREA)):
            print(f"scrub: word at 0x{o:X} points into scrubbed 0x{v:X}")
        # branches of every piece of code still executed - open code (placed + appended), entry
        # stubs, the stock start-up kept for start1 - must not land in scrubbed bytes
        sys.path.insert(0, os.path.join(HERE, 'tools'))
        from branchscan import bad_branches
        img_ = itcm_image(final)
        dirty = bytearray(cfg.get('scrub_area', SCRUB_AREA)[1])
        for a, b in spans:
            dirty[a:b] = b'\x01' * (b - a)
        stubs = [e for e, s_ in cfg['entries'] if s_ not in ARM_ENTRIES]
        ranges = [('arm', a, b) if a < 0x5DE or a >= 0x185D8 else ('thumb', a, b)
                  for a, b in cfg.get('keep_stock', STARTUP_STOCK)]
        ranges += [('arm', 0, 0x200)]
        bad = list(bad_branches(img_, ranges, lambda t: t < len(dirty) and dirty[t]))
        bad += [('open', s_, t) for s_, t in LINKED_BRANCHES if t < len(dirty) and dirty[t]]
        from branchscan import thumb_targets               # one b.w per stub, at its address
        bad += [('stub', s_, t) for e in stubs for s_, t in thumb_targets(img_, e, e + 4)
                if s_ == e and t < len(dirty) and dirty[t]]
        if bad:
            os.remove(out)                     # a refused build leaves no image behind
        assert not bad, 'branches into scrubbed bytes: ' + ', '.join(
            f'{m} 0x{s_:X} -> 0x{t:X}' for m, s_, t in bad[:8])
        print(f"scrub: branch scan clean ({len(LINKED_BRANCHES)} open-code branches, {len(stubs)} entry stubs, {len(ranges)} stock ranges)")
    print(f"{step}: wrote {out}")


if __name__ == '__main__':
    main()
