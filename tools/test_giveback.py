#!/usr/bin/env python3
"""test_giveback.py IMAGE MAP - the queue of a closed A-MPDU session is given back soon.

The chip has four queues for the sessions of all its stations.  Closing one marks its queue; the
TX thread empties it later and takes the mark away, and until then the host cannot open a session
there.  This plays the timers of the firmware, 10 ms and 1 s, and its TX thread, for closings at
any moment.  Red up to release 7.2.240.43, as in Marvell's: the tick of the seconds does it, at
its second visit, so one to two seconds later."""
import sys

from chipemu import Chip, check, done

CLOSING, VISITS, ACTIVE = 0x18B48, 0x18B58, 0x18B10
HARDWARE = ('mac_254_set_wait', 'mac_254_clr', 'txq_drain_hw', 'mac_ofs_sync', 'tx_done', 'ba_flush', 'air_window', 'mq_reset', 'mq_pop', 'led_mode1', 'led_mode2', 'led_off',
            'rx_buf_reclaim', 'txq_kick', 'tx_ps_dispatch', 'tx_evt', 'tid_queue')


class Clock:
    """The timers and the TX thread: every event for the thread is played at once."""

    def __init__(self, chip):
        self.chip, self.ms, self.events, self.posted, self.aged, self.flushed = chip, 0, [], 0, 0, []
        for name in HARDWARE:
            chip.replace(name)
        chip.replace('rom_q_91e', self.post)
        chip.replace('rtos_q_recv', self.receive)
        chip.replace('ps_buf_age', self.age)
        chip.replace('txq_flush_q', lambda: self.flushed.append((self.ms, chip.args(1)[0])))
        chip.put32(ACTIVE, 1)

    def age(self):
        self.aged += 1

    def post(self):
        queue, bits = self.chip.args(2)
        if queue == 3:
            self.events.append(bits)
            self.posted += 1

    def receive(self):
        if self.events:
            return self.events.pop(0)
        self.chip.stop()

    def tick(self):
        self.ms += 10
        self.chip.call('airtime_tick')
        self.chip.put([(self.chip.mem(0x18D02, 1)[0] + 1) & 7], 0x18D02)     # air_window() counts the ticks
        if self.ms % 1000 == 0:
            self.chip.call('host_tick', 0)
        if self.events:
            self.chip.call('tx_thread')


def main():
    chip = Chip(sys.argv[1], sys.argv[2])
    clock = Clock(chip)
    for _ in range(300):
        clock.tick()
    check('nothing closed: the TX thread is only woken by the seconds', clock.posted == 3, clock.posted)
    waits = []
    for closed_at in (0, 10, 30, 70, 250, 500, 990):
        while clock.ms % 1000 != closed_at:
            clock.tick()
        for queues in ((4,), (5, 7)):
            start, clock.flushed = clock.ms, []
            for q in queues:
                chip.put([1], CLOSING + q)
            while any(chip.mem(CLOSING + q, 1)[0] for q in queues) and clock.ms - start < 3000:
                clock.tick()
            waits.append(clock.ms - start)
            check(f'closed at {start % 1000} ms: queues {queues} emptied once, and no other', sorted(q for _, q in clock.flushed) == list(queues), clock.flushed)
            check('  and their visits start again from zero', chip.mem(VISITS, 8) == bytes(8), chip.mem(VISITS, 8).hex())
    check('given back within 100 ms', max(waits) <= 100, f'{min(waits)} to {max(waits)} ms')
    check('but not before 40 ms', min(waits) >= 40, f'{min(waits)} ms')
    clock.aged, start = 0, clock.ms
    chip.put([1], CLOSING + 6)
    while clock.ms - start < 5000:
        clock.tick()
    check('the frames kept for sleeping clients still age once a second', clock.aged == 5, clock.aged)
    return done('GIVEBACK')


if __name__ == '__main__':
    sys.exit(main())
