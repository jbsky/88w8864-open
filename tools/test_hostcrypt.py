#!/usr/bin/env python3
"""test_hostcrypt.py IMAGE MAP - the frames that the host has encrypted go out as they are.

With VLAN interfaces or one interface per client (per_sta_vif), each has a group key of its
own: mac80211 encrypts these group frames itself, and the driver says so in bit 0 of the
flags of the descriptor.  Up to release 7.2.240.41 the firmware did not look at it, and the
radio encrypted them once more, with the key of the BSS: no client could read them."""
import struct
import sys

from chipemu import Chip, check, done
from txframe import A, FR, STA, TxPath

DATA, QDATA, PROTECTED = 0x0208, 0x0288, 0x4000
GROUP = b'\xff' * 6
CCMP, TKIP = 2, 1                               # the radio encrypts the first as it sends, the firmware the second before


def main():
    chip = Chip(sys.argv[1], sys.argv[2])
    path = TxPath(chip)
    sent, crypted = [], []
    chip.replace('tx_hw_submit', lambda: sent.append(chip.args(5)) or 1)
    chip.replace('tkip_key_load', lambda: 1)
    for name in ('hwc_wep_tx', 'hwc_tkip_tx'):
        chip.replace(name, lambda name=name: crypted.append(name) or 1)

    def send(control, to, kind, flags):
        sent.clear(), crypted.clear()
        path.send(control, 64, 1, bytes(64), to, cipher=7, flags=flags, keys=(kind, kind))
        radio = bool(sent) and sent[0][3] == 0  # the frame goes with the number of a key
        return len(sent), radio, bool(crypted)

    for name, control, to in (('group frame', DATA, GROUP), ('frame to a client', DATA, A), ('QoS frame to a client', QDATA, A)):
        got = send(control | PROTECTED, to, CCMP, 0)
        check(name + ', CCMP: encrypted by the radio', got == (1, True, False), got)
        got = send(control | PROTECTED, to, CCMP, 1)
        check(name + ', CCMP by the host: goes as it is', got == (1, False, False), got)
        got = send(control | PROTECTED, to, TKIP, 0)
        check(name + ', TKIP: encrypted by the firmware', got == (1, False, True), got)
        got = send(control | PROTECTED, to, TKIP, 1)
        check(name + ', TKIP by the host: goes as it is', got == (1, False, False), got)
        got = send(control, to, CCMP, 0)
        check(name + ', not protected: goes as it is', got == (1, False, False), got)

    # a frame that waits for a client that sleeps: the queue writes in its header, the mark must stay
    for flags, radio in ((1, False), (0, True)):
        send(DATA | PROTECTED, GROUP, CCMP, flags)
        for off in (88, 90, 92, 94):
            chip.put(struct.pack('<H', 2), FR + off)
        sent.clear()
        chip.call('tx_submit_key', FR, 1, STA)
        check('after a wait, flag %d: %s' % (flags, 'encrypted by the radio' if radio else 'goes as it is'), (sent[0][3] == 0) == radio, sent)
    return done('HOSTCRYPT')


if __name__ == '__main__':
    sys.exit(main())
