#!/usr/bin/env python3
"""fw_itcm.py - helpers for in-place editing of the 88W8864 firmware image.

  itcm_image(fw)                  -> {addr: byte} view (bytes(...)) of the blocks
  write_itcm(fw, addr, data)      write data at ITCM addr, across blocks, fixing CRCs
  func_extents(asm_text)          {start: end} of every function in a disasm_re.py
                                  listing (end = next function start)
  dead_report(itcm, asm, f, live_callers)
                                  why FUNC f is (not) provably dead:
                                  - bl/b.w/b xrefs from outside f
                                  - literal words equal to f|1 (function pointers)
                                  - literal words equal to f (ARM pointers)
Usage (CLI): python3 fw_itcm.py <fw.bin> <disasm.asm> FUNC [FUNC...]
"""
import re
import struct
import sys

from patch_stock import crc32_mpeg2

BLOCK = 528


def blocks(fw):
    """yield (file_offset, itcm_addr, data_len) for every data block."""
    off = 16 + 512
    while off < len(fw) - 16:
        btype, base, length = struct.unpack_from('<III', fw, off)
        if btype == 4:
            break
        yield off, base, length
        off += 16 + length


def _block(addr, data):
    """type-1 block: header (type, ITCM address, length incl. CRC) + CRC, data + CRC32-MPEG2"""
    hdr = struct.pack('<III', 1, addr, len(data) + 4)
    return hdr + struct.pack('>I', crc32_mpeg2(hdr)) + data + struct.pack('>I', crc32_mpeg2(data))


def make_frame(img, end, extra=()):
    """the firmware file of ITCM content img[0:end], built by the format's rules alone: the
    plaintext block (ITCM 0x000-0x1FB) as the file header, consecutive 508-byte blocks up to
    end (the last one shorter), then for each (addr, data) of extra 508-byte blocks from addr
    (the last one zero-padded, as the image builder appends code), then the type-4 end block -
    no input image needed."""
    out = _block(0, bytes(img[0:PLAIN]))
    a = PLAIN
    while a < end:
        n = min(508, end - a)
        out += _block(a, bytes(img[a:a + n]))
        a += n
    for base, data in extra:
        for k in range(0, len(data), 508):
            out += _block(base + k, (bytes(data[k:k + 508]) + bytes(508))[:508])
    hdr = struct.pack('<III', 4, 0, 0)
    return out + hdr + struct.pack('>I', crc32_mpeg2(hdr))


def itcm_image(fw):
    img = bytearray(0x40000)
    img[0:508] = fw[16:16 + 508]
    for off, base, length in blocks(fw):
        n = length - 4
        img[base:base + n] = fw[off + 16:off + 16 + n]
    return bytes(img)


PLAIN = 508      # ITCM 0x000-0x1FB travels in the plaintext block (file offset 16): same
                 # format as the others, its last 4 bytes are the CRC32-MPEG2 of the 508


def write_itcm(fw, addr, data):
    """write data at ITCM addr into the plaintext block and the data blocks; recompute CRCs."""
    end = addr + len(data)
    touched = 0
    lo, hi = addr, min(end, PLAIN)
    if lo < hi:
        fw[16 + lo:16 + hi] = data[:hi - lo]
        struct.pack_into('>I', fw, 16 + PLAIN, crc32_mpeg2(bytes(fw[16:16 + PLAIN])))
        assert crc32_mpeg2(bytes(fw[16:16 + PLAIN + 4])) == 0
        touched += hi - lo
    for off, base, length in blocks(fw):
        n = length - 4
        lo, hi = max(addr, base), min(end, base + n)
        if lo >= hi:
            continue
        p = off + 16 + (lo - base)
        fw[p:p + hi - lo] = data[lo - addr:hi - addr]
        struct.pack_into('>I', fw, off + 16 + n,
                         crc32_mpeg2(bytes(fw[off + 16:off + 16 + n])))
        assert crc32_mpeg2(bytes(fw[off + 16:off + 16 + length])) == 0
        touched += hi - lo
    assert touched == len(data), f"0x{addr:X}+{len(data)}: only {touched} bytes in blocks"


def func_extents(asm):
    starts = sorted(int(m, 16) for m in re.findall(r'; ===== FUNC 0x([0-9A-F]+) ', asm))
    return {s: e for s, e in zip(starts, starts[1:] + [0x1BE7C])}


def dead_report(itcm, asm, f, live_ok=()):
    """returns list of reasons f may still be reachable (empty = dead)."""
    reasons = []
    ext = func_extents(asm)
    end = ext.get(f, f + 2)
    for m in re.finditer(r'\s+0x([0-9A-F]+): [AT] \S+\s+(?:bl|blx|b\.w|b)\s+#\S+\s+-> 0x([0-9A-F]+)', asm):
        site, tgt = int(m.group(1), 16), int(m.group(2), 16)
        if tgt == f and not (f <= site < end) and site not in live_ok:
            reasons.append(f"branch from 0x{site:X}")
    for val, kind in ((f | 1, 'thumb ptr'), (f, 'ptr')):
        pat = struct.pack('<I', val)
        i = itcm.find(pat)
        while i != -1:
            if i % 4 == 0 and not (f <= i < end):
                reasons.append(f"{kind} literal at 0x{i:X}")
            i = itcm.find(pat, i + 1)
    return reasons


def literal_readers(asm, lo, hi, exclude=()):
    """pc-relative loads (ldr/ldr.w/ldrh/ldrd... [pc, #imm]) whose target lies in
    [lo, hi), from functions not in exclude (start addresses).  Returns
    [(site, target, owner_function)]."""
    import bisect
    starts = sorted(int(m, 16) for m in re.findall(r'; ===== FUNC 0x([0-9A-F]+) ', asm))
    out = []
    for m in re.finditer(r'\s+0x([0-9A-F]+): T \S+\s+(ldr\S*|vldr)\s+\w+, \[pc, #(0x[0-9a-f]+|\d+)\]', asm):
        site = int(m.group(1), 16)
        tgt = ((site + 4) & ~3) + int(m.group(3), 0)
        if lo <= tgt < hi:
            own = starts[bisect.bisect_right(starts, site) - 1]
            if own not in exclude:
                out.append((site, tgt, own))
    for m in re.finditer(r'\s+0x([0-9A-F]+): T \S+\s+adr\s+\w+, #(0x[0-9a-f]+)', asm):
        site = int(m.group(1), 16)
        tgt = ((site + 4) & ~3) + int(m.group(2), 0)
        if lo <= tgt < hi:
            own = starts[bisect.bisect_right(starts, site) - 1]
            if own not in exclude:
                out.append((site, tgt, own))
    return out


def inbound_keeps(asm, regions, exclude_funcs=(), exclude_sites=()):
    """code of live functions that branches INTO a freed region (shared
    epilogues: compilers tail-merge 'pop {..., pc}' and jump to another
    function's copy).  Returns [(lo, hi)] byte spans to keep as stock bytes:
    from each target up to the first unconditional exit (pop ..pc / bx / b),
    following unconditional branches that land in a region again."""
    import bisect
    starts = sorted(int(m, 16) for m in re.findall(r'; ===== FUNC 0x([0-9A-F]+) ', asm))
    insn = {}
    for m in re.finditer(r'\n\s+0x([0-9A-F]+): ([AT]) ([0-9a-f]+)\s+(\S+)\s*([^\n]*)', asm):
        insn[int(m.group(1), 16)] = (len(m.group(3)) // 2, m.group(4), m.group(5), m.group(2))
    inreg = lambda a: any(lo <= a < hi for lo, hi in regions)
    todo = []
    for m in re.finditer(r'\s+0x([0-9A-F]+): [AT] \S+\s+(b\S*|bl|blx|cbn?z)\s+(?:\w+, )?#\S+\s+-> 0x([0-9A-F]+)', asm):
        site, tgt = int(m.group(1), 16), int(m.group(3), 16)
        own = starts[bisect.bisect_right(starts, site) - 1]
        if own in exclude_funcs or site in exclude_sites or inreg(site):
            continue
        if inreg(tgt):
            todo.append(tgt)
    keeps, seen = [], set()
    while todo:
        a = todo.pop()
        if a in seen:
            continue
        seen.add(a)
        lo = a
        while a in insn:
            n, op, args, mode = insn[a]
            ia = a
            a += n
            tail = re.search(r'-> 0x([0-9A-F]+)', args)
            if tail and op not in ('bl', 'blx'):
                t = int(tail.group(1), 16)
                if inreg(t):
                    todo.append(t)       # conditional targets too: the kept path may take them
            lit = re.search(r'\[pc, #(-?(?:0x[0-9a-fA-F]+|\d+))\]', args) if op.startswith('ldr') else None
            if lit:                      # a literal the kept path loads: keep its word as well
                la = (ia + 8 if mode == 'A' else (ia + 4) & ~3) + int(lit.group(1), 0)
                if inreg(la):
                    keeps.append((la & ~3, (la & ~3) + 4))
            if op in ('b', 'b.w') and tail:
                break
            if (op.startswith('pop') and 'pc' in args) or op == 'bx' or \
                    (op.startswith('ldm') and 'pc' in args):
                break
        keeps.append((lo, a))
    return sorted(keeps)


if __name__ == '__main__':
    fw = open(sys.argv[1], 'rb').read()
    asm = open(sys.argv[2]).read()
    img = itcm_image(fw)
    ext = func_extents(asm)
    for a in sys.argv[3:]:
        f = int(a, 0)
        r = dead_report(img, asm, f)
        print(f"0x{f:X}..0x{ext.get(f, 0):X} ({ext.get(f, 0) - f} B): "
              + ("DEAD (no other refs)" if not r else '; '.join(r)))
