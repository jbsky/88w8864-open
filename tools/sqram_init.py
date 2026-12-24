#!/usr/bin/env python3
"""sqram_init.py - initial SQRAM contents of the stock 88W8864 firmware.

The stock boot (ARM scatter-load, table at ITCM 0x186C0) expands compressed
initialised data from the image into SQRAM:
  0x1AD14 -> 0xC0002000  0xC bytes      plain copy
  0x1AD20 -> 0xC0003000  0x1F2C bytes   LZ77 (ARM __decompress1)
                                        includes the RF calibration table at
                                        0xC00031FC (u16 length + coefficients)
This re-implements the decompression (documented data, no stock code run).

  sqram_init(image) -> {dst: bytes}
Usage: python3 sqram_init.py <stock.bin> [out.bin]   (writes the 0xC0003000 area)
"""
import struct
import sys

from fw_itcm import itcm_image

SCATTER = 0x186C0


def decompress(src, i, n):
    out = bytearray()
    while len(out) < n:
        t = src[i]; i += 1
        lit = t & 3
        if lit == 0:
            lit = src[i]; i += 1
        m = t >> 4
        if m == 0:
            m = src[i]; i += 1
        out += src[i:i + lit - 1]; i += lit - 1
        if m:
            p = src[i]; i += 1
            hi = (t >> 2) & 3
            if hi == 3:
                hi = src[i]; i += 1
            p = len(out) - p - (hi << 8)
            for _ in range(m + 2):
                out.append(out[p]); p += 1
    return bytes(out[:n])


def sqram_init(img):
    out = {}
    for k in range(4):
        src, dst, n, fn = struct.unpack_from('<4I', img, SCATTER + 16 * k)
        if fn == 0xE4:
            out[dst] = img[src:src + n]
        elif fn == 0x84:
            out[dst] = decompress(img, src, n)
    return out


if __name__ == '__main__':
    img = itcm_image(open(sys.argv[1], 'rb').read())
    s = sqram_init(img)
    d = s[0xC0003000]
    print(f"0xC0003000: {len(d)} B, cal table length 0x{struct.unpack_from('<H', d, 0x1FC)[0]:X}")
    if len(sys.argv) > 2:
        open(sys.argv[2], 'wb').write(d)
