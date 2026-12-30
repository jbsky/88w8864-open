#!/usr/bin/env python3
"""test_softretry.py IMAGE MAP - the A-MPDU sessions that the firmware runs itself (os/softba.c), when the host asks
for it with bit 31 of the flags of its command.  The commands and the frames go through the code of the image; the
test plays the chip: it gives the frames back and brings the Block-Acks.  What only the radio can tell (does the
chip make an A-MPDU, does it send a BAR) is not here."""
import struct
import sys

from unicorn import UC_HOOK_CODE

from chipemu import Chip, check, done
from txframe import STA

OWN, MESH, A, B, C = (bytes.fromhex('02000000' + x) for x in ('0002', '0012', 'a001', 'b001', 'c001'))
BA_CTRL, BA_STA, BA_PEER, MAC = 0x2FB90, 0xC0005CD0, 0xC0005CF4, 0x8000A000
FRAMES, COMMAND, HEADER, RATES = 0xC0060000, 0xC000200C, 0x3C000, 0xC0051000
QDATA, MCS7, CLOCK_US = 0x0288, 0x701, 0x8000A600
QUEUE = {A: 5, B: 6, C: 7}                              # where the host has the session of each client
SECOND = 1000000
STA_RATES, HT_KBPS = 0x24938, 0x19260


class Air:
    def __init__(self, dbm=(60, 60, 60)):
        self.chip = c = Chip(*sys.argv[1:3])
        c.divides = True
        self.clock, self.n, self.air, self.freed, self.table = 0, 0, [], [], {}
        c.uc.hook_add(UC_HOOK_CODE, lambda *_: self.wait(1), begin=c.at['irq_save'], end=c.at['irq_save'])
        for i in range(8):
            c.put32(0xC00031A0 + 4 * i, 0x39800 + 4 * i)      # the write index of each hardware queue
            c.put32(0x39800 + 4 * i, 0)
            c.put(bytes([(i + 4) & 7]), 0xC0004DC8 + i)
            c.put32(RATES + 8 * i, MCS7)
            for j in range(2):
                self.table[0x118 + 2 * ((i + 4) & 7) + j] = (i, j)
        for name in ('sq_ent', 'sq_ent_20', 'sq_ent_60'):
            c.replace(name, lambda: RATES)
        for name in ('rom_q_91e', 'rx_stat_log', 'hif_c2c_set', 'mac_254_set_wait', 'mbox_wait', 'delay', 'dma_copy', 'hc_fetch',
                     'hif_c10_get'):
            c.replace(name)
        c.replace('buf_free', lambda: self.freed.append(c.args(1)[0]))
        c.replace('tx_submit_key', self.submit)
        c.replace('ba_tbl_wr', lambda: self.table.__setitem__(c.args(1)[0], tuple(c.args(3)[1:])) or 1)
        c.replace('ba_tbl_rd', self.read)
        c.put(bytes([64] * 96), 0x1979C)
        for i in range(8):      # HT_KBPS, long and short GI: a group of 25 ms at MCS7 has no limit but the window
            c.put32(0x19260 + 16 * i, 6500 * (1, 2, 3, 4, 6, 8, 9, 10)[i]), c.put32(0x19264 + 16 * i, 65000 * (1, 2, 3, 4, 6, 8, 9, 10)[i] // 9)
        c.put(bytes([4, 5, 6, 7]), 0x1982C)
        for i in range(24):
            c.put32(0x197CC + 4 * i, 3)
        c.put32(0x18B64 + 32, 14)
        self.sta = {who: STA + 0x200 * i for i, who in enumerate((A, B, C))}
        for i, who in enumerate((A, B, C)):
            c.put(who.ljust(13, b'\0') + bytes([i + 1]) + bytes(0x132), self.sta[who])
            c.put(bytes([dbm[i]]), HEADER + 11)
            for _ in range(40):
                c.call('softba_heard', self.sta[who], HEADER)

    def rate(self, who, kbps):
        """the choice of the rate has come to this one for a client"""
        s = STA_RATES + 596 * self.chip.mem(self.sta[who] + 13, 1)[0]
        self.chip.put32(HT_KBPS + 16 * 7, kbps)
        self.chip.put32(s + 44, 3), self.chip.put32(s + 104 + 8 * 3, MCS7)

    def ticks(self, seconds):
        for _ in range(int(seconds * 25)):
            self.wait(SECOND // 25)
            self.chip.call('softba_tick')

    def wait(self, us):
        self.clock += us
        self.chip.put32(CLOCK_US, self.clock)

    def read(self):
        i, a, b = self.chip.args(3)
        va, vb = self.table.get(i, (0, 0))
        self.chip.put32(a, va), self.chip.put32(b, vb)
        return 1

    def submit(self):
        fr, q, _ = self.chip.args(3)
        self.chip.put(struct.pack('<H', q), fr + 88)
        self.chip.put32(fr + 84, self.chip.u32(fr + 84) | 1)
        self.air.append(fr)
        return 1

    def command(self, action, who, flag, own):
        """the command of the host: 0 opens a session, 2 closes it, 4 asks if it can be opened"""
        c, q = self.chip, QUEUE[who]
        c.replace('sta_find_ctx', lambda: self.sta[who])
        c.replace('own_mac_get', lambda: c.put(own, c.args(1)[0]))
        c.put(b'\0', 0x18B48 + q)
        b = bytearray(64)
        struct.pack_into('<HHHHI', b, 0, 0x1125, 60, 0, 0, action)
        if action == 2:
            struct.pack_into('<II', b, 12, 0, q - 4)
        else:
            c.put32(BA_CTRL + 20 * q + 12, 0)
            b[15], b[24], b[28:34], b[36] = flag << 7, 16, who, q - 4
            b[37] = 3                                   # the client takes 64 KB
        c.put(b, COMMAND)
        c.call('hc_dispatch')

    def open(self, who, flag=1, own=OWN):
        c, q = self.chip, QUEUE[who]
        self.command(4, who, flag, own)
        c.call('softba_tick')
        c.put32(BA_STA + 4 * q, self.sta[who])
        c.put(who, BA_PEER + 7 * q)
        self.command(0, who, flag, own)

    def close(self, who):
        self.command(2, who, 0, OWN)

    def soft(self):
        """the clients whose session the chip has forgotten"""
        k = lambda who: self.chip.mem(0xC0004DC8 + QUEUE[who], 1)[0]
        return ''.join(n for n, who in zip('ABC', (A, B, C)) if self.table[0x118 + 2 * k(who)] == (0, 0))

    def send(self, who, n):
        """n frames of the host"""
        c, out = self.chip, []
        for _ in range(n):
            fr = FRAMES + 0x200 * (self.n % 512)
            self.n += 1
            c.put(bytes(116), fr)
            c.put(struct.pack('<HHH', 1500, QDATA, 0) + who + OWN + OWN + bytes(16), fr + 116)
            c.put32(fr + 4, fr + 116)
            c.put(b'\x05', fr)
            c.put32(fr + 28, 0x1000)
            c.put32(fr + 40, MCS7), c.put32(fr + 44, RATES)
            c.put(struct.pack('<H', 0x60), fr + 32)
            c.call('tx_prepare', fr, self.sta[who], QUEUE[who], 0)
            out.append(fr)
        return out

    def group(self, *queues):
        """what leaves; the chip gives the frames back at once"""
        self.air.clear()
        for q in queues or (0, 2):
            self.chip.call('txq_sched', q)
        return self.back()

    def back(self):
        for fr in self.air:
            self.chip.put32(fr + 84, self.chip.u32(fr + 84) & ~1)
        return list(self.air)

    def next(self):
        """the group that left with the last Block-Ack, or the one that the scheduler sends"""
        return self.back() or self.group()

    def block_ack(self, who, frames):
        c = self.chip
        seq = [c.u16(c.u32(fr + 4) + 24) >> 4 for fr in frames]
        f = bytearray((struct.pack('<HHH', 32, 0x94, 0) + OWN + who + bytes(14)).ljust(64, b'\0'))
        struct.pack_into('<HHQ', f, 32, 5, seq[0] << 4, sum(1 << (s - seq[0] & 0xFFF) for s in seq))
        c.put(f, HEADER)
        c.call('ba_bar_match', HEADER)
        self.over()

    def over(self):
        """the thread that waits for the Block-Acks"""
        self.air.clear()
        for q in (0, 2):
            self.chip.call('ba_rtx_run', q)
        while self.chip.call('softba_poll'):
            pass


def cold():
    """the chip starts again without losing its memory: our variables must not keep what was there"""
    c = Chip(*sys.argv[1:3])
    at = [c.at[n] for n in ('ses', 'heard', 'cfg', 'refused')]
    for a in at:
        c.put(b'\xA5' * 64, a)
    c.call('os_boot')
    return all(c.mem(a, 4) == bytes(4) for a in at) and c.mem(c.at['ses'] + 60, 4) == bytes(4), min(at), max(at)


def main():
    clean, low, high = cold()
    check('a start clears our variables', clean)
    check('  they are clear of the ROM kernel, which writes after 0x3076C', 0x31000 <= low and high < 0x39000, hex(low))
    b = Air()
    mine = [0x118 + 2 * b.chip.mem(0xC0004DC8 + QUEUE[A], 1)[0] + i for i in (0, 1)]
    b.open(A, flag=0)
    chip = [b.table[i] for i in mine]
    check('the host does not ask: the chip has the session', b.soft() == '')
    b.close(A)
    b.open(A), b.open(B)
    check('it asks: two sessions of the firmware', b.soft() == 'AB', b.soft())
    b.open(C, flag=0, own=MESH)
    check('  a session without the flag stays with the chip', b.soft() == 'AB', b.soft())
    b.close(C)
    b.open(C)
    check('  a third client, heard as well as the others, too', b.soft() == 'AB', b.soft())
    b.close(C), b.close(B)

    fr = b.send(A, 6)
    check('the frames leave in order', b.group() == fr)
    b.block_ack(A, fr[:2] + fr[3:])
    check('the Block-Ack frees what the client has', sorted(b.freed) == fr[:2] + fr[3:], len(b.freed))
    again = b.next()
    check('  and only what is missing goes again', again == [fr[2]], len(again))
    b.block_ack(A, [fr[2]])
    check('  until it has all of them, each freed once', sorted(b.freed) == fr, len(b.freed))
    b.close(A)
    b.chip.call('softba_tick')
    b.open(A, flag=0)
    check('closed, then opened without the flag: the chip has it as before', [b.table[i] for i in mine] == chip)

    b = Air()
    b.open(A), b.open(B)
    fa, fb = b.send(A, 4), b.send(B, 4)
    first = b.group()
    check('two clients: one group at a time in the chip', first in (fa, fb), len(first))
    b.block_ack(A if first == fa else B, first)
    second = b.next()
    check('  then the one of the other client', second == (fb if first == fa else fa), len(second))

    b = Air()
    b.open(A), b.open(B)
    b.wait(6 * SECOND)
    fb = b.send(B, 2)
    b.open(C)
    check('silent for 6 s: its place goes to the third client', b.soft() == 'BC', b.soft())
    check('  the one that has frames keeps them', b.group() == fb)

    for name, dbm, end in (('the third client is weaker by 14 dB: the strongest one leaves', (56, 60, 70), 'BC'),
                           ('  by 4 dB only: nobody leaves', (56, 60, 60), 'AB'),
                           ('  it is the strongest one: nobody leaves', (56, 60, 40), 'AB')):
        b = Air(dbm)
        b.open(A), b.open(B)
        fr = b.send(A, 2)
        b.group()
        b.command(4, C, 1, OWN)
        b.block_ack(A, fr)
        b.open(C)
        check(name, b.soft() == end, b.soft())

    b = Air()
    b.rate(A, 144400)
    b.open(A)
    check('a fast client stays with the chip, which is faster', b.soft() == '', b.soft())
    b = Air()
    b.rate(A, 72200)
    b.open(A)
    check('  one stream at its best does not', b.soft() == 'A', b.soft())
    b.rate(A, 144400)
    b.ticks(4)
    slow = b.soft()
    b.rate(A, 65000), b.ticks(0.2), b.rate(A, 144400), b.ticks(4)
    check('  it comes closer: nothing for some seconds', slow + b.soft() == 'AA', slow + b.soft())
    b.ticks(2)
    check('  then the chip has it', b.soft() == '', b.soft())

    b = Air()
    b.open(A)
    for _ in range(1000):
        if b.soft() == '':
            break
        b.chip.call('softba_late', 0)
    check('a client that never answers goes back to the chip', b.soft() == '')
    b.chip.call('softba_tick')
    b.close(A), b.open(A)
    check('  it stays there for a minute', b.soft() == '')
    b.close(A), b.wait(61 * SECOND), b.open(A)
    check('  then the firmware tries again', b.soft() == 'A')
    return done('SOFTRETRY')


if __name__ == '__main__':
    sys.exit(main())
