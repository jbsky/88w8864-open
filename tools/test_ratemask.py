#!/usr/bin/env python3
"""test_ratemask.py IMAGE MAP - an 802.11ac station is only sent the rates that the host left it.

"iw set bitrates" makes the driver take rates out of what it says of a station.  For each station
the firmware builds a ladder, from which the rate control chooses.  At its foot it put HT rates of
its own choice for every 802.11ac station, whatever the host had left: a station that should only
get MCS 3 was sent MCS 4 too, and one that should get no HT at all was sent some.  Red up to release
7.2.240.42.  Without a mask the ladders must stay what they were."""
import struct
import sys

from chipemu import Chip, check, done

RADIO, STATIONS, LADDERS = 0x1E758, 0x20304, 0x24938
HOST_CMD = 0xC000200C                                   # where the firmware copies the command (hc_fetch)
BAND, WIDTH, GUARD = RADIO + 0xE4, RADIO + 0xE8, RADIO + 56
HARDWARE = ('peer_tbl_init', 'peer_pool_init', 'mq_count_locked', 'tim_update_if', 'bss_mgmt_rate', 'cam_add', 'cam_evict', 'msg_take',
            'hc_reply_len', 'hc_reply_err')
LEGACY = (1, 2, 5.5, 11, 22, 6, 9, 12, 18, 24, 36, 48, 54, 72)
OFDM, FEW, NONE, MAC = 0x1FE0, 0x02A0, 0xFFFF, bytes((2, 0, 0, 0, 0, 9))
FULL = {1: (0xFF, 0xFFFE), 2: (0xFFFF, 0xFFFA), 3: (0xFFFFFF, 0xFFEA)}     # HT rates, VHT map (MCS 0 to 9) by number of streams


WHOLE = {1: 'M1/20 M2/20 M2/40 M3/20 M3/40 M4/40 V1.2/80 V1.3/80 V1.4/80 V1.5/80 V1.5/80s V1.6/80 V1.6/80s V1.7/80 V1.7/80s V1.8/80 V1.8/80s V1.9/80s',
         2: 'M0/20 M1/40 M2/40 M8/20 M10/40 V1.2/80 V2.2/80 V2.3/80 V2.4/80 V2.4/80s V2.5/80 V2.5/80s V2.6/80 V2.6/80s V2.7/80 V2.7/80s V2.8/80 V2.8/80s V2.9/80s',
         3: 'M0/20 M1/20 M2/40 M8/40 M9/40 V1.2/80 V2.1/80 V2.2/80 V2.3/80 V3.2/80 V3.2/80s V2.4/80 V2.4/80s V3.4/80 V3.4/80s V3.5/80 V3.5/80s V3.7/80 V3.7/80s V3.8/80 V3.8/80s V3.9/80s'}


def block(legacy, ht, vht, ht_cap=0x01EF, vht_cap=0x0F8259B2, width=2):
    """what the driver says of the station (struct peer_info), 80 MHz"""
    b = struct.pack('<IIHHBB6sIIIB', legacy, ht, 0x000C, ht_cap, 0x17, 0, bytes(6), 0, vht, vht_cap, width)
    assert len(b) == 33
    return b


def ladder(chip):
    """what the rate control can choose, slowest first: L<Mbit/s>, M<MCS>/<MHz>, V<streams>.<MCS>/<MHz>, s: short guard interval"""
    k = chip.mem(chip.call('sta_find_ctx', chip.put(MAC)) + 13, 1)[0]
    out, base = [], LADDERS + 596 * k
    for i in range((chip.u32(base + 88) + 1) & 0xFF):
        w = chip.u32(base + 104 + 8 * i)
        kind, bw, sgi, idx = w & 3, w >> 4 & 3, w >> 6 & 1, w >> 8 & 0x7F
        name = 'L%g' % LEGACY[idx] if kind == 0 else 'M%d/%d' % (idx, 20 << bw) if kind == 1 else 'V%d.%d/%d' % ((idx >> 4) + 1, idx & 15, 20 << bw)
        out.append(name + 's' * sgi)
    return out


def joins(chip, *rates):
    chip.call('sta_remove', chip.put(MAC))
    at = chip.put(MAC + bytes(2) + block(*rates))
    assert chip.call('sta_add', 1, at, 1, 1, at + 8, 0, 0) == 1
    return ladder(chip)


def told(chip, *rates):
    """host command 0x11F0: new rates for a station that is there"""
    b = chip.put(bytes(8) + MAC + block(*rates), HOST_CMD)
    chip.call(next(n for n in chip.at if n.startswith('hc_11f0')), 0, b)     # the compiler may have dropped one that is always the same
    return ladder(chip)


def main():
    chip = Chip(sys.argv[1], sys.argv[2])
    chip.call('os_boot')
    for name in HARDWARE:
        chip.replace(name)
    chip.call('sta_lists_init')
    chip.put32(BAND, 1), chip.put32(WIDTH, 4), chip.put32(GUARD, 3)
    few = {'L6', 'L12', 'L24'}
    for n, (ht, vht) in FULL.items():
        for how in (joins, told):
            when = '%d streams, %s, ' % (n, 'joins' if how is joins else 'is told')
            got = how(chip, OFDM, ht, vht)
            check(when + 'everything left: the same ladder as ever', ' '.join(got) == WHOLE[n], got)
            got = how(chip, FEW, ht & 8, vht)
            check(when + 'only MCS 3 of HT', 'V%d.7/80s' % n in got and all(r[0] == 'V' or r[:3] == 'M3/' or r in few for r in got) and got[0][0] != 'V', got)
            got = how(chip, FEW, 0, vht | 0xFFFC)
            check(when + 'no HT, VHT with one stream', set(r for r in got if r[0] != 'V') == few and 'V1.7/80s' in got and all(r[0] != 'V' or r[:3] == 'V1.' for r in got), got)
            got = how(chip, FEW, ht & 8, NONE)
            check(when + 'only MCS 3 of HT, no VHT', any(r[:3] == 'M3/' for r in got) and all(r[:3] == 'M3/' or r in few for r in got), got)
            got = how(chip, FEW, 0, NONE)
            check(when + 'neither HT nor VHT', set(got) == few, got)
            got = how(chip, OFDM, ht, NONE)
            check(when + 'no VHT: up to the top of HT', got[-1][0] == 'M' and any(r.startswith('M%d/40' % (8 * min(n, 2) - 1)) for r in got) and not any(r[0] == 'V' for r in got), got)
    return done('RATEMASK')


if __name__ == '__main__':
    sys.exit(main())
