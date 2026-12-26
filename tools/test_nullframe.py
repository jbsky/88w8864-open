#!/usr/bin/env python3
"""test_nullframe.py IMAGE MAP - the null frames of the host go out.

hostapd sends one to a client it has not heard for a while: no acknowledgement, the client
has gone.  A null frame has no body, and up to release 7.2.240.39 the firmware dropped it
with the empty frames.  The radio sends nothing for a length of zero, so it goes with four
bytes, all zero, as the null frames of the firmware itself do."""
import struct
import sys

from chipemu import Chip, check, done
from txframe import FR, TxPath

NULL, QNULL, DATA, QDATA, MGMT = 0x0248, 0x02C8, 0x0208, 0x0288, 0x00B0
JUNK = bytes(range(0xA1, 0xB1))
CASES = [  # name, frame control, length, queue, length once sent (None: dropped)
    ('null', NULL, 0, 1, 4), ('null, voice queue', NULL, 0, 3, 4),
    ('QoS null', QNULL, 0, 1, 4), ('QoS null, voice queue', QNULL, 0, 3, 4),
    ('null, power save bit', NULL | 0x1000, 0, 1, 4), ('QoS null, more data', QNULL | 0x2000, 0, 2, 4),
    ('data, empty', DATA, 0, 1, None), ('QoS data, empty', QDATA, 0, 1, None),
    ('management, empty', MGMT, 0, 1, None), ('CF-ack without data', 0x0258, 0, 1, None),
    ('null, 5000 bytes', NULL, 5000, 1, None), ('data, 5000 bytes', DATA, 5000, 1, None),
    ('data, 16 bytes', DATA, 16, 1, 16), ('QoS data, 16 bytes', QDATA, 16, 1, 16),
    ('management, 16 bytes', MGMT, 16, 1, 16), ('null, 4 bytes', NULL, 4, 1, 4)]


def main():
    chip = Chip(sys.argv[1], sys.argv[2])
    path = TxPath(chip)
    for name, control, length, queue, want in CASES:
        posts, freed = path.send(control, length, queue, JUNK)
        if want is None:
            check(name + ': dropped', (len(posts), freed) == (0, 1), (len(posts), freed))
            continue
        frame = posts[0] if posts else bytes(48)
        body = bytes(4) if not length else JUNK[:length]
        report = chip.mem(FR + 104, 2) == b'\x55\x5A'
        check(f'{name}: sent, {want} bytes', (len(posts), freed) == (1, 0) and struct.unpack_from('<H', frame)[0] == want
              and frame[32:32 + want] == body and report, (len(posts), freed, frame[:2].hex(), frame[32:36].hex(), report))
    return done('NULLFRAME')


if __name__ == '__main__':
    sys.exit(main())
