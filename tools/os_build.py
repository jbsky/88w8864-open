#!/usr/bin/env python3
"""os_build.py - assemble / compile one os/ module to an object.

  .S / .s : arm-none-eabi-as (Thumb-1 hand-written modules, -mcpu=arm946e-s)
  .c      : arm-none-eabi-gcc -march=armv6t2 -mthumb -Os (Thumb-2 like stock,
            no hardware divide, no unaligned access), freestanding, then as.
            Uses a local arm-none-eabi-gcc, else runs it over ssh on the host
            named by $OS_CC_SSH (source on stdin, assembly on stdout).
C modules must not define .data/.bss: firmware globals are reached through
their fixed stock addresses.
"""
import os
import shutil
import subprocess
import time

CFLAGS = ['-march=armv6t2', '-mthumb', '-Os', '-fno-store-merging', '-ffreestanding', '-fno-builtin',
          # no if-conversion: Thumb-2 IT blocks are mis-emulated by unicorn under
          # hooks (a conditional store inside an IT block was skipped), and the
          # emulator must run the same code as the chip
          '-fno-if-conversion', '-fno-if-conversion2',
          '-nostdlib', '-mno-unaligned-access', '-fno-common', '-fomit-frame-pointer',
          '-Wall', '-Werror', '-std=gnu11', '-ffunction-sections', '-fdata-sections']
OSDIR = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'os')


def inlined(src):
    """the source with its local headers (#include "x.h") in place, and theirs: remote compilation needs no files"""
    out = []
    for l in open(src).read().splitlines():
        out.append(inlined(os.path.join(os.path.dirname(src), l.split('"')[1])) if l.startswith('#include "') else l)
    return '\n'.join(out) + '\n'


def c_to_asm(src):
    code = inlined(src)
    cmd = ['arm-none-eabi-gcc'] + CFLAGS + os.environ.get('OS_DEFS', '').split() + \
        ['-S', '-x', 'c', '-', '-o', '-']
    if not shutil.which('arm-none-eabi-gcc'):
        host = os.environ.get('OS_CC_SSH')
        assert host, 'no local arm-none-eabi-gcc: set OS_CC_SSH=user@host'
        cmd = ['ssh', '-o', 'ConnectTimeout=10', host, ' '.join(cmd)]
    for _ in range(5):                   # ssh refused under parallel load: retry
        r = subprocess.run(cmd, input=code, capture_output=True, text=True)
        if r.returncode != 255 or cmd[0] != 'ssh':
            break
        time.sleep(2)
    assert r.returncode == 0, f"{src}: {r.stderr}"
    return r.stdout


def build_obj(src, obj):
    if src.endswith('.c'):
        s = obj + '.s'
        open(s, 'w').write(c_to_asm(src))
        subprocess.run(['arm-none-eabi-as', '-o', obj, s], check=True)
        h = subprocess.run(['arm-none-eabi-objdump', '-h', obj], check=True,
                           capture_output=True, text=True).stdout
        for sec in ('.data', '.bss'):
            for l in h.splitlines():
                p = l.split()
                if len(p) > 2 and p[1] == sec:
                    assert int(p[2], 16) == 0, f"{src}: {sec} not allowed"
    else:
        subprocess.run(['arm-none-eabi-as', '-mcpu=arm946e-s'] +
                       os.environ.get('OS_ASFLAGS', '').split() + ['-o', obj, src], check=True)


def sections(obj):
    """[(name, size, align)] of the code/rodata sections of an object."""
    out = []
    h = subprocess.run(['arm-none-eabi-objdump', '-h', obj], check=True,
                       capture_output=True, text=True).stdout.splitlines()
    for l in h:
        p = l.split()
        if len(p) >= 7 and p[0].isdigit() and (p[1].startswith('.text') or p[1].startswith('.rodata')):
            size = int(p[2], 16)
            if size:
                out.append((p[1], size, 1 << int(p[6].split('**')[1])))
    return out


def data_sections(obj):
    """names of the sections whose bytes are read as DATA at run time: .rodata*
    and code with pc-relative loads (literal pools, adr).  Such sections must
    not go to the appended area: there the data view is not the image (it is
    the RAM above the stock BSS, used at run time) - only instruction fetches
    see the appended blocks."""
    out = set()
    d = subprocess.run(['arm-none-eabi-objdump', '-d', obj], check=True, capture_output=True,
                       text=True).stdout
    sec = None
    for l in d.splitlines():
        if l.startswith('Disassembly of section '):
            sec = l.split()[-1].rstrip(':')
        elif sec and ('[pc' in l or '\tadr' in l or '\t.word' in l):
            out.add(sec)
    h = subprocess.run(['arm-none-eabi-objdump', '-h', obj], check=True,
                       capture_output=True, text=True).stdout.splitlines()
    for l in h:
        p = l.split()
        if len(p) >= 7 and p[0].isdigit() and p[1].startswith('.rodata'):
            out.add(p[1])
    return out
