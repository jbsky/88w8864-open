#!/usr/bin/env python3
"""chipemu.py - run functions of a built image on a PC (needs the Python module unicorn).

Only for the tests: the memory of the chip is plain memory, and nothing of its hardware
is there.  A test replaces the functions that need the hardware (Chip.replace)."""
import os
import struct
import sys

from unicorn import UC_ARCH_ARM, UC_HOOK_CODE, UC_HOOK_MEM_WRITE, UC_MODE_THUMB, Uc
from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_PC, UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_SP

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path += [HERE, os.path.dirname(HERE)]
from fw_itcm import itcm_image  # noqa: E402

END, STACK, SCRATCH = 0xE0000000, 0x3F000, 0x3F100
ROM_MEMCLR, ROM_UDIV = 0xFFFF782C, 0xFFFF79FC


class Chip:
    def __init__(self, image, names):
        """names: the file maps/STEP.map of this image"""
        self.at = {}
        for line in open(names):
            addr, name = line.split()
            self.at[name] = int(addr, 16) & ~1
        uc = self.uc = Uc(UC_ARCH_ARM, UC_MODE_THUMB)
        uc.mem_map(0, 0x40000)
        uc.mem_write(0, bytes(itcm_image(open(image, 'rb').read()))[:0x40000])
        for base in (0x80000000, 0x90000000, 0xC0000000):
            uc.mem_map(base, 0x100000)
        uc.mem_map(END, 0x1000)
        uc.mem_map(0xFFFF0000, 0x10000)
        uc.hook_add(UC_HOOK_CODE, self._rom, begin=0xFFFF0000, end=0xFFFFFFFF)
        self.running = False
        self.divides = False        # test_ratemask.py and test_guard.py hold ladders noted with 0 for each division

    def _return(self, value):
        self.uc.reg_write(UC_ARM_REG_R0, value & 0xFFFFFFFF)
        self.uc.reg_write(UC_ARM_REG_PC, self.uc.reg_read(UC_ARM_REG_LR) | 1)

    def _rom(self, uc, addr, size, _):
        if addr == ROM_MEMCLR:
            uc.mem_write(uc.reg_read(UC_ARM_REG_R0), bytes(uc.reg_read(UC_ARM_REG_R1)))
        if addr == ROM_UDIV and self.divides:
            return self._return(uc.reg_read(UC_ARM_REG_R0) // max(1, uc.reg_read(UC_ARM_REG_R1)))
        self._return(0)

    def args(self, n):
        """the first n arguments of the function that starts (from a replacement)"""
        sp = self.uc.reg_read(UC_ARM_REG_SP)
        return [self.uc.reg_read(UC_ARM_REG_R0 + i) if i < 4 else self.u32(sp + 4 * i - 16) for i in range(n)]

    def replace(self, name, func=None):
        """func() runs in place of the function and gives its result (0 without func)"""
        def hook(uc, addr, size, _):
            self._return((func() if func else 0) or 0)
        self.uc.hook_add(UC_HOOK_CODE, hook, begin=self.at[name], end=self.at[name])

    def on_write(self, addr, func):
        """func(value) at each write to addr"""
        def hook(uc, access, a, size, value, _):
            func(value & 0xFFFFFFFF)
        self.uc.hook_add(UC_HOOK_MEM_WRITE, hook, begin=addr, end=addr)

    def stop(self):
        """ends call() before the function returns (a thread never does)"""
        self.running = False
        self.uc.emu_stop()

    def call(self, name, *args):
        uc = self.uc
        sp = STACK - 4 * max(0, len(args) - 4) & ~7
        for i, a in enumerate(args[:4]):
            uc.reg_write(UC_ARM_REG_R0 + i, a)
        uc.mem_write(sp, struct.pack('<%dI' % len(args[4:]), *args[4:]))
        uc.reg_write(UC_ARM_REG_SP, sp)
        uc.reg_write(UC_ARM_REG_LR, END | 1)
        self.running = True
        uc.emu_start(self.at[name] | 1, END, count=2000000)
        assert not self.running or uc.reg_read(UC_ARM_REG_PC) == END, name + ' did not return'
        return uc.reg_read(UC_ARM_REG_R0)

    def put(self, data, addr=SCRATCH):
        self.uc.mem_write(addr, bytes(data))
        return addr

    def put32(self, addr, value):
        self.uc.mem_write(addr, struct.pack('<I', value))

    def mem(self, addr, n):
        return bytes(self.uc.mem_read(addr, n))

    def u32(self, addr):
        return struct.unpack('<I', self.mem(addr, 4))[0]

    def u16(self, addr):
        return struct.unpack('<H', self.mem(addr, 2))[0]


bad = 0


def check(name, ok, got=''):
    global bad
    bad += not ok
    print('ok  ' if ok else 'FAIL', name, '' if ok else got)


def done(title):
    print(title + ':', 'RED' if bad else 'GREEN')
    return bad > 0
