#!/usr/bin/env python3
"""txframe.py - one frame of the host through the transmit path of an image (chipemu.py).

tx_thread -> tx_from_host -> tx_prepare -> tx_submit_key -> tx_hw_submit -> tx_desc_post
are the code of the image; only the waits, the DMA from the host and the search of the
station are replaced."""
import struct

BUF, FR, STA = 0xC0040100, 0xC0040100 - 116, 0x39000
CHAIN, IDX, RING, DOORBELL = 0xC00051E0, 0x39800, 0xC0050000, 0x9000A160
A, B = bytes.fromhex('020000000001'), bytes.fromhex('020000000002')


class TxPath:
    def __init__(self, chip):
        self.chip, self.posts, self.freed = chip, [], 0
        for name in ('tx_done', 'tx_ps_dispatch', 'tx_evt', 'hdma_start', 'dma_wait_ack', 'dma_chain_kick', 'hif_c2c_set', 'txq_kick'):
            chip.replace(name)
        chip.replace('rtos_q_recv', self.wait)
        chip.replace('rtos_ev_get', lambda: 1)            # no Block-Ack to look at
        chip.replace('tx_pick_q', lambda: self.once('queue', 1))
        chip.replace('rx_chain_build', lambda: self.once('chain', 100))
        chip.replace('sta_find_ctx', lambda: STA)
        chip.replace('buf_free', self.free)
        chip.on_write(DOORBELL, self.post)

    def once(self, what, value):
        first, self.asked[what] = not self.asked.get(what), True
        return value if first else 0

    def wait(self):
        if not self.once('event', 1):
            self.chip.stop()
        return 1

    def free(self):
        self.freed += self.chip.args(1)[0] == FR

    def post(self, _):
        self.posts.append(self.chip.mem(BUF, 48))

    def send(self, control, length, queue=1, body=b'', to=A, cipher=1, flags=0, keys=(0, 0), qos=7):
        """the descriptor of the driver and its frame; cipher 1: no key; keys: kind of the pairwise and of the group key"""
        c = self.chip
        self.posts, self.freed, self.asked = [], 0, {}
        frame = struct.pack('<HHH', length, control, 0) + to + B + B
        desc = bytearray(64)
        desc[1], desc[30], desc[31], desc[56] = queue, 1, 0x5A, flags      # 1, 0x5A: a report is asked, its number
        struct.pack_into('<H', desc, 2, qos if control & 0x80 else 0)
        struct.pack_into('<H', desc, 8, 32 + length)
        sta = bytearray(0x140)
        sta[0:6] = to
        struct.pack_into('<HH', sta, 8, 1, 1)
        sta[48:52] = bytes((1, 1) + keys)
        sta[142] = cipher
        for addr, value in ((0x18B10, 1), (0x18B64 + 40, 0), (CHAIN + 4, 1), (CHAIN + 48, BUF), (0x18B64 + 32, 14), (0x8000A000, RING)):
            c.put32(addr, value)
        for k in range(14):
            c.put32(0xC0003168 + 4 * k, IDX + 8 * k)
            c.put32(0xC00031A0 + 4 * k, IDX + 8 * k + 4)
            c.put32(0x2DE58 + 4 * k, 0)
        c.put(b'\1', 0x18B64)
        c.put(desc, CHAIN + 296)
        c.put(frame.ljust(32, b'\0') + body, BUF)
        c.put(b'\xEE' * 116, FR)
        c.put(sta, STA)
        c.call('tx_thread')
        return self.posts, self.freed
