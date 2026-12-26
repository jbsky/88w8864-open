#!/usr/bin/env python3
"""test_keyslots.py IMAGE MAP - the peers of a mesh keep their keys, however often they come back.

The chip decrypts with a table of 64 keys, one per entry of the station table, plus one
group key per BSS.  The group key of a mesh peer needs an entry as well.  This runs the
functions of the image through what a router does: its own four BSSs, six peers on three
meshes that leave and come back in any order.  After each step:
  - the pairwise and the group key of every peer are in the slots that rx_decrypt() reads;
  - every entry of the table is either free, a station, or the slot of a group key.
Red up to release 7.2.240.40: the slot of a group key could be the one of a station."""
import random
import struct
import sys

from chipemu import Chip, check, done

KEYTBL, FREE, USED, ENTRY = 0xC00BA21C, 0x201EC, 0x201F8, 0x20304
HARDWARE = ('peer_tbl_init', 'peer_pool_init', 'mq_count_locked', 'tim_update_if', 'bss_mgmt_rate', 'sta_slot_init')


class Host:
    """The driver: it numbers the stations, and the group keys of the mesh peers, from 1."""

    def __init__(self, chip):
        self.chip, self.ids, self.peers = chip, set(), {}

    def number(self):
        n = next(i for i in range(1, 65) if i not in self.ids)
        self.ids.add(n)
        return n

    def add(self, mac, bss, aid=0):
        n = self.number() if aid else 0
        rates = bytes(4) + struct.pack('<I', 0xFFF) + bytes(30)
        block = self.chip.put(mac + bytes(2) + rates)
        ok = self.chip.call('sta_add', bss, block, aid, n, block + 8, 0, 0) == 1
        if ok and aid:
            self.peers[mac] = {'bss': bss, 'ids': [n]}
        elif aid:
            self.ids.discard(n)
        return ok

    def key(self, mac, group):
        p, key = self.peers[mac], random.randbytes(16)
        if group and len(p['ids']) == 1:
            p['ids'].append(self.number())
        flags = 2 | p['ids'][1] << 8 if group else 8
        block = bytearray(0x50)
        struct.pack_into('<HIIH16s', block, 2, 2, flags, group, 16, key)
        block[0x3A:0x40] = mac
        self.chip.call('key_set', self.chip.put(block), 0)
        p['group' if group else 'pair'] = key

    def remove(self, mac, keys_first):
        if keys_first:
            for flags in (2, 8):
                block = bytearray(0x50)
                struct.pack_into('<HI', block, 2, 2, flags)
                block[0x3A:0x40] = mac
                self.chip.call('key_del', self.chip.put(block))
        self.chip.call('sta_remove', self.chip.put(mac))
        self.ids -= set(self.peers.pop(mac)['ids'])


def lost_keys(chip, host):
    """(mac, kind) of the keys that are not where rx_decrypt() looks"""
    out = []
    for mac, p in host.peers.items():
        ctx = chip.call('sta_find_ctx', chip.put(mac))
        sid, e31, e33 = chip.u16(ctx + 8), chip.mem(ctx + 0x31, 1)[0], chip.mem(ctx + 0x33, 1)[0]
        if 'pair' in p and chip.mem(KEYTBL + 16 * (sid - 1), 16) != p['pair']:
            out.append((mac.hex(':'), 'pairwise'))
        if 'group' in p and not (e31 & 0x80 and e33 == 2 and chip.mem(KEYTBL + 16 * (e31 & 0x3F), 16) == p['group']):
            out.append((mac.hex(':'), 'group'))
    return out


def walk(chip, head):
    seen, e = [], chip.u32(head)
    while e and len(seen) <= 64:
        seen.append((e - ENTRY) // 276)
        e = chip.u32(e)
    return seen


def entries_ok(chip, host):
    free, used = walk(chip, FREE), walk(chip, USED)
    group = []
    for mac in host.peers:
        e31 = chip.mem(chip.call('sta_find_ctx', chip.put(mac)) + 0x31, 1)[0]
        group += [e31 & 0x3F] if e31 & 0x80 else []
    return sorted(free + used + group) == list(range(64)) and chip.u32(FREE + 8) == len(free) and chip.u32(USED + 8) == len(used)


def router(chip):
    chip.call('sta_lists_init')
    host = Host(chip)
    for bss in range(4):
        host.add(bytes((2 + 4 * bss, 0, 0, 0, 0, 1)), bss)
    return host


def join(host, mac, bss, aid):
    ok = host.add(mac, bss, aid)
    if ok:
        host.key(mac, 0)
        host.key(mac, 1)
    return ok


def main():
    random.seed(7)
    chip = Chip(sys.argv[1], sys.argv[2])
    for name in HARDWARE:
        chip.replace(name)

    host = router(chip)
    peers = [(bytes((2 + 4 * bss, 0, 0, 0, 1, who)), bss, who) for bss in (1, 2, 3) for who in (1, 2)]
    for p in peers:
        join(host, *p)
    lost = lost_keys(chip, host)
    check('six peers, first time: every key in its slot', not lost, lost)

    wrong, table, first = 0, True, None
    for turn in range(400):
        mac, bss, who = random.choice(peers)
        host.remove(mac, random.random() < 0.5)
        join(host, mac, bss, who)
        lost = lost_keys(chip, host)
        wrong += bool(lost)
        first = first or (lost and (turn, lost))
        table = table and entries_ok(chip, host)
    check('400 reconnections: every key in its slot', not wrong, '%d times not, first: %s' % (wrong, first))
    check('400 reconnections: no entry lost, none used twice', table)

    host.key(peers[0][0], 1)
    host.key(peers[3][0], 0)
    check('new keys during a link: every key in its slot', not lost_keys(chip, host) and entries_ok(chip, host))

    for mac, _, _ in peers:
        host.remove(mac, False)
    check('all gone: 60 entries free again', chip.u32(FREE + 8) == 60, chip.u32(FREE + 8))

    host, n = router(chip), 0
    while host.add(struct.pack('>HI', 0x1200, n), 0, 1 + n):
        n += 1
        host.key(struct.pack('>HI', 0x1200, n - 1), 0)
    check('60 stations, then no more', n == 60, n)
    mac = struct.pack('>HI', 0x1200, 5)
    host.ids.discard(60)
    host.key(mac, 1)
    lost = [x for x in lost_keys(chip, host) if x[1] == 'pairwise']
    check('table full: a group key does not take the slot of a station', not lost, lost)
    return done('KEYSLOTS')


if __name__ == '__main__':
    sys.exit(main())
