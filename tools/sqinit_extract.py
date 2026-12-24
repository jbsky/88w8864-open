#!/usr/bin/env python3
"""sqinit_extract.py <stock.bin> <out.txt> - one-time extraction of the initial SQRAM data of
the stock 88W8864 firmware 7.2.x into a committed source (os/data/sqram_init.txt).

The stock boot expands an LZ77 blob (image 0x1AD20) to 0xC0003000, 0x1F2C bytes (sqram_init.py);
the open boot (os/boot.c) copies the same bytes, stored raw.  The text keeps the layout visible:
the RF calibration table (u16 length + coefficients at 0xC00031FC, memory note
firmware_88w8864_cal_table) and the initial values of the SQRAM globals around it.
Format: '#' comments, '@<hex address>' sets the address, then hex bytes, 32 per line;
'z <n>': n zero bytes; '&name' or '&name+k': a word holding a linked symbol's address."""
import os, struct, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
from fw_itcm import itcm_image
from sqram_init import sqram_init

BASE, CAL = 0xC0003000, 0xC00031FC


def main(argv):
    d = bytes(sqram_init(itcm_image(open(argv[0], 'rb').read()))[BASE])
    ncal = 2 + struct.unpack_from('<H', d, CAL - BASE)[0]
    parts = [(BASE, CAL, 'SQRAM globals, initial values'),
             (CAL, CAL + ncal, 'RF calibration table: u16 length, then filter / PLL coefficients'),
             (CAL + ncal, BASE + len(d), 'SQRAM globals, initial values')]
    with open(argv[1], 'w') as f:
        f.write(f"# sqram_init.txt - initial SQRAM data, 0x{BASE:08X}-0x{BASE + len(d):08X} ({len(d)} B), copied by\n"
                f"# os/boot.c at reset.  Provenance: Marvell 88W8864 firmware 7.2.x (stock/88W8864.bin), LZ77\n"
                f"# blob at image 0x1AD20, expanded by sqram_init.py; extracted by tools/sqinit_extract.py.\n"
                f"# Hardware data with provenance (tools/stockbytes.allow), not code.\n")
        for lo, hi, why in parts:
            f.write(f"\n# 0x{lo:08X}-0x{hi:08X} {hi - lo} B: {why}\n@{lo:08X}\n")
            for a in range(lo, hi, 32):
                f.write(d[a - BASE:min(hi, a + 32) - BASE].hex() + '\n')
    return 0


def load(path, syms=None, words=None):
    """(base, bytes) of a sqram_init.txt / dtcm_data.txt file.  '&name' / '&name+k' is a 32-bit
    word holding a linked symbol's address (+1: Thumb); syms resolves it; the (address, name)
    of each such word is appended to the list 'words'."""
    base, out, addr = None, bytearray(), None
    for line in open(path):
        line = line.split('#')[0].strip()
        if not line:
            continue
        if line.startswith('@'):
            addr = int(line[1:], 16)
            if base is None:
                base = addr
            assert addr == base + len(out), f"{path}: gap at 0x{addr:X}"
            continue
        if line.startswith('&'):
            name, _, k = line[1:].partition('+')
            assert syms is not None and name in syms, f"{path}: unresolved {line}"
            if words is not None:
                words.append((base + len(out), name))
            out += (syms[name] + int(k or 0, 0)).to_bytes(4, 'little')
            continue
        if line.startswith('z '):
            out += bytes(int(line[2:]))
            continue
        out += bytes.fromhex(line)
    return base, bytes(out)


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
