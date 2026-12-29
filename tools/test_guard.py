#!/usr/bin/env python3
"""test_guard.py IMAGE MAP - no short guard interval toward a station that does not take it.

Each station says for which widths it takes the short guard interval, and "iw set bitrates lgi-5"
makes the driver take these bits out.  The ladder of an 802.11ac station held the short one from
MCS 4 or 5 up without looking at them, and its MCS 9 at 80 MHz existed in no other form.  Red up to
release 7.2.240.44, as in Marvell's.  A station that takes it must keep the ladder it had."""
import sys

import test_ratemask as rates
from chipemu import Chip, check, done

HT20, HT40, VHT80 = 0x20, 0x40, 0x60                    # the bits of the short guard interval: HT at 20 and 40 MHz, VHT (80 and 160 MHz)
HT, VHT = 0x01EF, 0x0F8259B2


def main():
    chip = Chip(sys.argv[1], sys.argv[2])
    chip.call('os_boot')
    for name in rates.HARDWARE:
        chip.replace(name)
    chip.call('sta_lists_init')
    chip.put32(rates.BAND, 1), chip.put32(rates.WIDTH, 4), chip.put32(rates.GUARD, 3)
    for n, (ht, vht) in rates.FULL.items():
        for how in (rates.joins, rates.told):
            when = '%d streams, %s, ' % (n, 'joins' if how is rates.joins else 'is told')
            left = rates.OFDM, ht, vht
            got = how(chip, *left)
            check(when + 'takes it: the same ladder as ever', ' '.join(got) == rates.WHOLE[n], got)
            got = how(chip, *left, HT & ~(HT20 | HT40), VHT & ~VHT80)
            check(when + 'does not take it: none', not any(r.endswith('s') for r in got), [r for r in got if r.endswith('s')])
            check('  and MCS 9 is still there', 'V%d.9/80' % n in got, got)
            got = how(chip, *left, HT, VHT & ~VHT80)
            check(when + 'takes it at 20 and 40 MHz only', not any(r.endswith('/80s') for r in got), [r for r in got if r.endswith('s')])
            got = how(chip, *left, HT & ~(HT20 | HT40), VHT)
            check(when + 'takes it at 80 MHz only', ' '.join(got) == rates.WHOLE[n], got)
    got = rates.joins(chip, rates.OFDM, 0xFFFF, rates.NONE, HT & ~(HT20 | HT40), 0)
    check('802.11n station that does not take it: none', got and not any(r.endswith('s') for r in got), got)
    return done('GUARD')


if __name__ == '__main__':
    sys.exit(main())
