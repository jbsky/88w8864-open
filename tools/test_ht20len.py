#!/usr/bin/env python3
"""test_ht20len.py IMAGE MAP - how long an A-MPDU of the chip may be (rt_limit): 3 ms for a client of 802.11n at 20 MHz, never more bytes than it takes; the limits of the stock at 40 MHz."""
import re
import sys

from chipemu import Chip, check, done

STA = int(re.search(r'define\s+STA_TABLE\s+(0x[0-9A-Fa-f]+)', open('os/map.h').read())[1], 16)
RATES = {0: 6500, 7: 65000, 8: 13000, 12: 78000, 15: 130000, 23: 195000}        # kbit/s, long guard interval


def main():
    chip = Chip(sys.argv[1], sys.argv[2]); chip.divides = True
    for i, k in RATES.items():
        chip.put32(0x19260 + 16 * i, k)
    for factor, most in ((3, 65535), (0, 8191)):
        chip.uc.mem_write(STA + 276 + 0x2A, bytes([factor]))
        for i, k in RATES.items():
            got, want = chip.call('rt_limit', 1, i, 0, 1), min(k * 3000 // 8000, most)
            check(f'MCS {i} at 20 MHz, client that takes {most} bytes', abs(got - want) <= 1, f'{got}, {want} expected')
        for i, n in ((0, 2531), (7, 25313), (15, 50625)):
            got = chip.call('rt_limit', 1, i, 1, 1)
            check(f'MCS {i} at 40 MHz, client that takes {most} bytes', got == min(n, most), f'{got}, {min(n, most)} expected')
    done('test_ht20len')


if __name__ == '__main__':
    main()
