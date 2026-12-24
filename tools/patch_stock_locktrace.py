#!/usr/bin/env python3
"""patch_stock_locktrace.py - find WHEN the stock firmware locks its PLLs.

Bisection aid for the open-source firmware (jbs0 never locks the PLL).  Every
`bl` of the stock reset init function (FUNC 0x55A, ITCM execution addresses)
after the clock/power-up call is redirected to a stub that calls the original
target, then records the SoC reference PLL (0x800020AC) and RF PLL
(0x8000A0AC) status into SQRAM:

  slot N @ 0xC0061000 + 32*N : [soc, rf, 0xA5000000|N, target] after the call,
                               [soc, rf] before it at +16

Read after boot:  echo "7 c0061000" > regrdwr ...  (tools: locktrace_read.sh)
Stubs live in appended CRC blocks at 0x30000 (hybrid technique).

Usage: python3 patch_stock_locktrace.py <stock 88W8864.bin> <out.bin>
"""
import os
import struct
import subprocess
import sys
import tempfile

from patch_stock import crc32_mpeg2, make_block, find_block_for_addr, patch_block

HOOK_BASE = 0x30000
SLOT_BASE = 0xC0061000

# (call site, expected target) in FUNC 0x55A, from disasm_re.py on the
# ITCM image; 0x564/0x568 run before 0xE292 enables clocks: not traced.
SITES_RESET = [
    (0x56E, 0xE292), (0x57A, 0x14A56), (0x582, 0xB660), (0x586, 0x14A50),
    (0x590, 0x1666E), (0x594, 0x6DD0), (0x598, 0x6E02), (0x59C, 0x731C),
    (0x5A0, 0x2B70), (0x5A4, 0x50A8), (0x5A8, 0x6D74), (0x5AC, 0x548C),
    (0x5B0, 0x54AC), (0x5B4, 0x6DA0), (0x5B8, 0x2BF8), (0x5BC, 0x516C),
    (0x5CE, 0x12586),
]
# FUNC 0xE292 (radio/clock orchestrator called by the reset init); 0xE2C2
# (0x17B48) takes a stack argument and is left untraced - its effect shows
# in the "before" values of the next call.
SITES_E292 = [
    (0xE296, 0xE1BE), (0xE29C, 0xE274), (0xE2A2, 0x171A4), (0xE2A8, 0x16C64),
    (0xE2AC, 0x124DC), (0xE2B0, 0xEF94), (0xE2B4, 0xE988), (0xE2C8, 0x11B1A),
    (0xE2CC, 0x11B48), (0xE2D0, 0x11964), (0xE2D6, 0xF500), (0xE2DC, 0xE286),
    (0xE2E2, 0x11F7E), (0xE2E6, 0x12DD0),
]
# FUNC 0x11F7E (where the SoC reference PLL 0x800020AC locks), every bl
SITES_11F7E = [(0x11F9C, 0xE92E), (0x11FB8, 0x10700), (0x11FBE, 0x16C24), (0x11FC6, 0x10716), (0x11FCC, 0x16C24), (0x11FD2, 0x105C2), (0x11FD8, 0x105DC), (0x11FDE, 0x10658), (0x11FEC, 0x10A10), (0x11FF4, 0x12228), (0x11FFC, 0x10898), (0x1200E, 0x10E48), (0x12014, 0x122BC), (0x1201A, 0x10972), (0x12022, 0x12182), (0x1202E, 0x1072A), (0x12032, 0x10EA8), (0x1203A, 0x12182), (0x12042, 0x10B9A), (0x12048, 0x10CF4), (0x12052, 0x1216A), (0x12056, 0x10EC8), (0x1205E, 0x121A6), (0x12084, 0x10EE0), (0x1208A, 0x10D2A), (0x12092, 0x105B0), (0x1209E, 0xCAC8), (0x120A4, 0x11E5E), (0x120AA, 0xDD54), (0x120B4, 0x1072A), (0x120BC, 0x1072A), (0x120C6, 0x1072A), (0x120D0, 0x1072A), (0x120D8, 0x10700), (0x120DE, 0x16C24), (0x120E6, 0x10716), (0x120EC, 0x16C24), (0x120F4, 0x118F8)]
# FUNC 0xCAC8 (first SoC PLL 0->1 transition, inside 0x11F7E)
SITES_CAC8 = [(0xCAD0, 0xCA54), (0xCAD8, 0x16C24), (0xCAE0, 0xCA54), (0xCAE6, 0x16C24), (0xCAF0, 0xE430), (0xCAFA, 0xE494), (0xCAFE, 0xC5B6), (0xCB04, 0x118F8), (0xCB08, 0xC142), (0xCB0C, 0x10EA8), (0xCB16, 0xC24A), (0xCB1C, 0x118F8), (0xCB20, 0x10EC8), (0xCB3A, 0xE494), (0xCB46, 0xE494), (0xCB52, 0xE494), (0xCB5E, 0xE494), (0xCB66, 0xE494), (0xCB6E, 0xE494), (0xCB76, 0xE494), (0xCB7E, 0xE494), (0xCBA6, 0xE494), (0xCBAE, 0xE494), (0xCBB6, 0xE494), (0xCBBE, 0xE494), (0xCBC2, 0xC7E0)]
SOC_ONLY = os.environ.get('SOC_ONLY') == '1'
N_MAX = int(os.environ.get('N_MAX', '999'))
N_MIN = int(os.environ.get('N_MIN', '0'))
SITES = {'e292': SITES_E292, '11f7e': SITES_11F7E, 'cac8': SITES_CAC8}.get(os.environ.get('TRACE'), SITES_RESET)[N_MIN:N_MAX]


def bl_decode(hw1, hw2, pc):
    s = (hw1 >> 10) & 1
    imm10 = hw1 & 0x3FF
    j1 = (hw2 >> 13) & 1
    j2 = (hw2 >> 11) & 1
    imm11 = hw2 & 0x7FF
    i1 = 1 ^ (j1 ^ s)
    i2 = 1 ^ (j2 ^ s)
    off = (s << 24) | (i1 << 23) | (i2 << 22) | (imm10 << 12) | (imm11 << 1)
    if s:
        off -= 1 << 25
    return pc + 4 + off


def bl_encode(pc, target):
    off = target - (pc + 4)
    assert -(1 << 24) <= off < (1 << 24) and not off & 1
    off &= (1 << 25) - 1
    s = (off >> 24) & 1
    i1 = (off >> 23) & 1
    i2 = (off >> 22) & 1
    imm10 = (off >> 12) & 0x3FF
    imm11 = (off >> 1) & 0x7FF
    j1 = (1 ^ i1) ^ s
    j2 = (1 ^ i2) ^ s
    hw1 = 0xF000 | (s << 10) | imm10
    hw2 = 0xD000 | (j1 << 13) | (j2 << 11) | imm11
    return struct.pack('<HH', hw1, hw2)


def build_stubs():
    lines = ['.syntax unified', '.thumb', '.text', '.global _start', '_start:']
    for n, (_, tgt) in enumerate(SITES):
        lines += [
            f'.balign 4', f'stub{n}:',
            '  push {r0, r1, r2, r3, r4, r5, lr}',
            '  ldr r2, =0x800020AC', '  ldr r2, [r2]',
            ('  movs r3, #0' if SOC_ONLY else '  ldr r3, =0x8000A0AC'),
            ('  nop' if SOC_ONLY else '  ldr r3, [r3]'),
            f'  ldr r1, =0x{SLOT_BASE + 32 * n + 16:x}',
            '  str r2, [r1]', '  str r3, [r1, #4]',
            '  pop {r0, r1, r2, r3}',
            f'  ldr r4, =0x{tgt | 1:x}',
            '  blx r4',
            '  movs r4, r0', '  movs r5, r1',
            '  ldr r2, =0x800020AC', '  ldr r2, [r2]',
            ('  movs r3, #0' if SOC_ONLY else '  ldr r3, =0x8000A0AC'),
            ('  nop' if SOC_ONLY else '  ldr r3, [r3]'),
            f'  ldr r1, =0x{SLOT_BASE + 32 * n:x}',
            '  str r2, [r1]', '  str r3, [r1, #4]',
            f'  ldr r2, =0x{0xA5000000 | n:x}', '  str r2, [r1, #8]',
            f'  ldr r2, =0x{tgt:x}', '  str r2, [r1, #12]',
            '  movs r0, r4', '  movs r1, r5',
            '  pop {r4, r5, pc}',
            '.ltorg',
        ]
    src = '\n'.join(lines) + '\n'
    with tempfile.TemporaryDirectory() as d:
        s, o, e, b = (os.path.join(d, x) for x in ('s.S', 's.o', 's.elf', 's.bin'))
        open(s, 'w').write(src)
        subprocess.run(['arm-none-eabi-as', '-mcpu=arm946e-s', '-o', o, s], check=True)
        subprocess.run(['arm-none-eabi-ld', f'-Ttext=0x{HOOK_BASE:x}', '-o', e, o], check=True)
        nm = subprocess.run(['arm-none-eabi-nm', e], check=True,
                            capture_output=True, text=True).stdout
        subprocess.run(['arm-none-eabi-objcopy', '-O', 'binary', e, b], check=True)
        code = open(b, 'rb').read()
    addrs = {}
    for line in nm.splitlines():
        v, _, name = line.split()
        if name.startswith('stub'):
            addrs[int(name[4:])] = int(v, 16)
    return code, addrs


def main():
    src, out = sys.argv[1], sys.argv[2]
    fw = bytearray(open(src, 'rb').read())
    assert struct.unpack_from('<I', fw, 0)[0] == 1
    assert struct.unpack_from('<I', fw, len(fw) - 16)[0] == 4
    code, addrs = build_stubs()

    for n, (site, tgt) in enumerate(SITES):
        info = find_block_for_addr(fw, site)
        assert info, f"no block for 0x{site:X}"
        _, boff, _, doff = info
        assert doff + 4 <= 508, f"site 0x{site:X} straddles a block"
        hw1, hw2 = struct.unpack_from('<HH', fw, boff + 16 + doff)
        got = bl_decode(hw1, hw2, site)
        assert got == tgt, f"0x{site:X}: bl -> 0x{got:X}, expected 0x{tgt:X}"
        patch_block(fw, boff, doff, bl_encode(site, addrs[n]))

    blocks = b''
    for i in range(0, len(code), 508):
        chunk = (code[i:i + 508] + b'\x00' * 508)[:508]
        blk = make_block(HOOK_BASE + i, chunk)
        assert crc32_mpeg2(blk[:16]) == 0 and crc32_mpeg2(blk[16:]) == 0
        blocks += blk
    out_fw = bytes(fw[:-16]) + blocks + bytes(fw[-16:])
    open(out, 'wb').write(out_fw)
    print(f"{len(SITES)} sites patched, {len(code)} B of stubs in "
          f"{len(blocks) // 528} block(s) at 0x{HOOK_BASE:X}; wrote {out}")


if __name__ == '__main__':
    main()
