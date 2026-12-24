#!/usr/bin/env python3
"""branchscan.py - machine-level branch targets of code ranges (publication gate helper).

thumb_targets(img, lo, hi) / arm_targets(img, lo, hi) decode, at every halfword (Thumb) or
word (ARM) of [lo, hi), the direct branches - Thumb-2 BL / BLX / B.W (T4) / B<c>.W (T3),
16-bit B (T2) / B<c> (T1), CBZ / CBNZ; ARM B / BL / BLX(imm) - and yield (site, target).
Literal pools inside the ranges decode as junk: callers only act on targets that land in a
set they care about (scrubbed stock bytes), so a stray match is a report, not a failure of
the decoder.  Literal-word scans (scrub_refs, stockrefs) cannot see branch-borne references:
this is the scan that can.

CLI: branchscan.py <image.bin> <ref.bin> thumb|arm lo hi [lo hi ...] - print branches from
those ranges whose target holds bytes that differ from <ref.bin> AND equal the scrub trap."""
import struct, sys, os
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))


def _sx(v, bits):
    return v - (1 << bits) if v & (1 << (bits - 1)) else v


def thumb_targets(img, lo, hi):
    for o in range(lo & ~1, hi - 1, 2):
        h1 = struct.unpack_from('<H', img, o)[0]
        if h1 & 0xF800 in (0xF000,) and o + 4 <= hi:       # 32-bit branch family
            h2 = struct.unpack_from('<H', img, o + 2)[0]
            s, j1, j2 = (h1 >> 10) & 1, (h2 >> 13) & 1, (h2 >> 11) & 1
            op = h2 & 0xD000
            if op in (0xD000, 0x9000, 0xC000):              # BL, B.W (T4), BLX
                i1, i2 = 1 - (j1 ^ s), 1 - (j2 ^ s)
                off = _sx((s << 24) | (i1 << 23) | (i2 << 22) | ((h1 & 0x3FF) << 12) | ((h2 & 0x7FF) << 1), 25)
                t = o + 4 + off
                yield o, (t & ~3) if op == 0xC000 else t
            elif op == 0x8000 and (h1 >> 6) & 0xF < 0xE:     # B<c>.W (T3)
                off = _sx((s << 20) | (j2 << 19) | (j1 << 18) | ((h1 & 0x3F) << 12) | ((h2 & 0x7FF) << 1), 21)
                yield o, o + 4 + off
        elif h1 & 0xF800 == 0xE000:                          # B (T2)
            yield o, o + 4 + _sx((h1 & 0x7FF) << 1, 12)
        elif h1 & 0xF000 == 0xD000 and (h1 >> 8) & 0xF < 0xE:  # B<c> (T1)
            yield o, o + 4 + _sx((h1 & 0xFF) << 1, 9)
        elif h1 & 0xF500 == 0xB100:                          # CBZ / CBNZ
            yield o, o + 4 + ((((h1 >> 9) & 1) << 6) | (((h1 >> 3) & 0x1F) << 1))


def arm_targets(img, lo, hi):
    for o in range(lo & ~3, hi - 3, 4):
        w = struct.unpack_from('<I', img, o)[0]
        if w & 0x0E000000 == 0x0A000000:                     # B / BL / BLX(imm, cond 0xF)
            t = o + 8 + (_sx(w & 0xFFFFFF, 24) << 2)
            if w >> 28 == 0xF:
                t += ((w >> 24) & 1) << 1
            yield o, t


def bad_branches(img, ranges, dirty):
    """ranges: [(mode, lo, hi)]; dirty(addr) -> True when the target is a scrubbed byte."""
    for mode, lo, hi in ranges:
        gen = thumb_targets if mode == 'thumb' else arm_targets
        for site, t in gen(img, lo, hi):
            if 0 <= t < len(img) and dirty(t):
                yield mode, site, t


if __name__ == '__main__':
    from fw_itcm import itcm_image
    img = itcm_image(open(sys.argv[1], 'rb').read())
    ref = itcm_image(open(sys.argv[2], 'rb').read())
    mode, nums = sys.argv[3], [int(x, 16) for x in sys.argv[4:]]
    dirty = lambda t: img[t] != ref[t] and img[t:t + 2] in (b'\xfe\xde', b'\xde\xfe')
    hits = list(bad_branches(img, [(mode, a, b) for a, b in zip(nums[::2], nums[1::2])], dirty))
    for m, s, t in hits:
        print(f"{m} 0x{s:05X} -> 0x{t:05X} (scrubbed)")
    sys.exit(1 if hits else 0)
