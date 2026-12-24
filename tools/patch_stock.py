#!/usr/bin/env python3
"""
patch_stock.py - Patch stock 88W8864 firmware with custom hostcmd hook.

Patches the stock firmware to redirect the hostcmd dispatch through a
custom trampoline at ITCM 0x30000+. The stock firmware handles all radio
initialization (BBP, PHY, calibration) while our hook code can intercept
and modify command handling.

Usage:
    python3 patch_stock.py <stock_fw.bin> <output.bin> [--hook <hook.bin>]

If --hook is not specified, builds a default hook that:
  - Counts hostcmds (SQRAM 0xC0030000)
  - Reports custom firmware version 0x0702CA01

Architecture:
    - Patch: ITCM 0x1094 (ubfx r0,r0,#0,#15) → B.W 0x30000
    - Hook: ITCM 0x30000+ (custom Thumb-2 code)
    - Return: B.W 0x1098 (continue stock dispatch)
"""

import struct
import sys
import os


def crc32_mpeg2(data, init=0):
    """CRC-32/MPEG-2: poly=0x04C11DB7, init=0, no reflection, big-endian."""
    crc = init & 0xFFFFFFFF
    for byte in data:
        crc ^= (byte << 24)
        for _ in range(8):
            if crc & 0x80000000:
                crc = ((crc << 1) & 0xFFFFFFFF) ^ 0x04C11DB7
            else:
                crc = (crc << 1) & 0xFFFFFFFF
    return crc


def encode_b_w(instr_addr, target):
    """Encode Thumb-2 B.W (unconditional branch, encoding T4).
    Returns (hw1, hw2) halfwords."""
    offset = target - (instr_addr + 4)
    assert -16777216 <= offset <= 16777214, f"Offset {offset} out of B.W range (±16MB)"
    assert offset % 2 == 0, "Target must be halfword aligned"

    if offset < 0:
        S = 1
        offset_u = offset + (1 << 25)
    else:
        S = 0
        offset_u = offset

    offset_u >>= 1
    imm11 = offset_u & 0x7FF
    offset_u >>= 11
    imm10 = offset_u & 0x3FF
    offset_u >>= 10
    I2 = (offset_u >> 0) & 1
    I1 = (offset_u >> 1) & 1

    J1 = (~(I1 ^ S)) & 1
    J2 = (~(I2 ^ S)) & 1

    hw1 = 0xF000 | (S << 10) | imm10
    hw2 = 0x9000 | (J1 << 13) | (J2 << 11) | imm11
    return hw1, hw2


def encode_branch(instr_addr, target):
    """Return 4 bytes (little-endian) for B.W instruction."""
    hw1, hw2 = encode_b_w(instr_addr, target)
    return struct.pack('<HH', hw1, hw2)


def find_block_for_addr(fw, itcm_addr):
    """Find the firmware file block containing a given ITCM address.
    Returns (block_index, file_offset, base_addr, data_offset) or None."""
    offset = 528  # skip file header (16) + plaintext (512)
    block_idx = 0
    while offset < len(fw) - 16:
        btype = struct.unpack_from('<I', fw, offset)[0]
        if btype == 4:  # footer
            break
        baddr = struct.unpack_from('<I', fw, offset + 4)[0]
        if baddr <= itcm_addr < baddr + 508:
            return (block_idx, offset, baddr, itcm_addr - baddr)
        block_idx += 1
        offset += 528
    return None


def patch_block(fw, file_offset, data_offset, new_bytes):
    """Patch bytes within a block's data area and fix CRC."""
    n = len(new_bytes)
    fw[file_offset + 16 + data_offset:file_offset + 16 + data_offset + n] = new_bytes
    # Recompute data CRC (508 bytes of data → 4 bytes CRC)
    new_crc = crc32_mpeg2(bytes(fw[file_offset + 16:file_offset + 16 + 508]))
    struct.pack_into('>I', fw, file_offset + 16 + 508, new_crc)
    # Verify
    assert crc32_mpeg2(fw[file_offset + 16:file_offset + 16 + 512]) == 0


def make_block(itcm_addr, data_508):
    """Create a 528-byte firmware block (16B header + 508B data + 4B CRC)."""
    assert len(data_508) == 508
    hdr_data = struct.pack('<III', 1, itcm_addr, 512)
    hdr_crc = crc32_mpeg2(hdr_data)
    header = hdr_data + struct.pack('>I', hdr_crc)
    data_crc = crc32_mpeg2(data_508)
    return header + data_508 + struct.pack('>I', data_crc)


def build_default_hook():
    """Build the default hook code (Thumb-2, loaded at ITCM 0x30000).

    The hook contains two entry points:
    A) Hostcmd hook at 0x30000 (entry from ITCM 0x1094):
       1. Executes the replaced ubfx r0, r0, #0, #15
       2. Increments counter at SQRAM 0xC0030000
       3. Jumps back to stock dispatch at 0x1098

    B) RX multicast bypass hook at 0x30030 (entry from ITCM 0x6A86):
       For mesh: skip firmware decrypt for multicast Protected frames.
       Firmware can't decrypt multicast (no MGTK support) and would drop them.
       Instead, deliver them to host with Protected=1 for mac80211 SW decrypt.
       1. Reload frame_control, test Protected bit
       2. If Protected: test multicast bit (addr1[0] bit 0)
       3. If multicast+Protected → skip to delivery (0x6B0C)
       4. If unicast+Protected → return to stock decrypt (0x6A8C)
       5. If not Protected → skip to delivery (0x6B0C)
    """
    code = bytearray(508)
    pc = 0

    # === Part A: Hostcmd hook (entry at 0x30000) ===

    # ubfx r0, r0, #0, #15 (the replaced instruction)
    code[pc:pc+4] = bytes([0xC0, 0xF3, 0x0E, 0x00]); pc += 4

    # push {r1, r2}
    struct.pack_into('<H', code, pc, 0xB406); pc += 2

    # movw r1, #0x0000
    struct.pack_into('<HH', code, pc, 0xF240, 0x0100); pc += 4

    # movt r1, #0xC003  → r1 = 0xC0030000
    struct.pack_into('<HH', code, pc, 0xF2CC, 0x0103); pc += 4

    # ldr r2, [r1, #0]
    struct.pack_into('<H', code, pc, 0x680A); pc += 2

    # adds r2, r2, #1
    struct.pack_into('<H', code, pc, 0x3201); pc += 2

    # str r2, [r1, #0]
    struct.pack_into('<H', code, pc, 0x600A); pc += 2

    # pop {r1, r2}
    struct.pack_into('<H', code, pc, 0xBC06); pc += 2

    # b.w 0x1098 (from 0x30000 + pc)
    code[pc:pc+4] = encode_branch(0x30000 + pc, 0x1098); pc += 4

    # === Part B: RX multicast bypass hook (entry at 0x30030) ===
    # Pad to offset 0x30 within block
    rx_hook_offset = 0x30
    for i in range(pc, rx_hook_offset, 2):
        struct.pack_into('<H', code, i, 0xBF00)
    pc = rx_hook_offset

    RX_HOOK_ADDR = HOOK_ADDR + rx_hook_offset  # 0x30030

    # At entry: r6 = pcie_dma_data ptr
    # [r6+0] = fwlen, [r6+2] = frame_control, [r6+6] = addr1[0] (byte 0 of DA)
    # Replaces: ldrh r1,[r6,#2]; lsls r1,r1,#17; bpl 0x6B0C (6 bytes at 0x6A86)

    # ldrh r1, [r6, #2]          ; frame_control
    # --- RX Hook B: Bypass ALL firmware decrypt ---
    # Simply deliver every frame to host. Mac80211 handles all crypto in SW.
    # For Protected frames: mac80211 SW decrypt.
    # For unprotected: direct delivery (same as stock).
    # This avoids firmware buffer corruption for both multicast AND unicast.
    #
    # Just emit: B.W RX_DELIVER_ADDR (unconditional jump to delivery path)
    code[pc:pc+4] = encode_branch(RX_HOOK_ADDR + pc - rx_hook_offset, RX_DELIVER_ADDR); pc += 4

    # Fill rest with Thumb NOP (0xBF00)
    for i in range(pc, 508, 2):
        struct.pack_into('<H', code, i, 0xBF00)

    return bytes(code)


# === Constants ===
HOOK_ADDR = 0x30000          # ITCM address for hook code
PATCH_ADDR = 0x1094          # ITCM address of ubfx to replace
RETURN_ADDR = 0x1098         # Where to jump back after hook
VERSION_ADDR = 0x01DC8       # ITCM address of fw_release_num literal
CUSTOM_VERSION = 0x0702CA01  # Custom version: 7.2.CA.01

# RX multicast bypass
RX_PATCH_ADDR = 0x668A       # ITCM address of ldrh+lsls+bpl to replace (6 bytes)
RX_HOOK_ADDR = 0x30030       # Entry point for RX hook in our block
RX_DELIVER_ADDR = 0x6710     # "deliver to host" path (bpl target for not-Protected)
RX_DECRYPT_ADDR = 0x6690     # continue stock decrypt path (Protected unicast)


def main():
    if len(sys.argv) < 3:
        print(f"Usage: {sys.argv[0]} <stock_fw.bin> <output.bin> [--hook <hook.bin>]")
        sys.exit(1)

    stock_path = sys.argv[1]
    output_path = sys.argv[2]

    hook_bin = None
    if '--hook' in sys.argv:
        idx = sys.argv.index('--hook')
        hook_path = sys.argv[idx + 1]
        with open(hook_path, 'rb') as f:
            hook_bin = f.read()
        assert len(hook_bin) <= 508, f"Hook binary too large ({len(hook_bin)} > 508)"

    # Load stock firmware
    fw = bytearray(open(stock_path, 'rb').read())
    print(f"Loaded {stock_path}: {len(fw)} bytes")

    # Verify file structure
    ftype = struct.unpack_from('<I', fw, 0)[0]
    assert ftype == 1, f"Bad file header type: {ftype}"
    footer_type = struct.unpack_from('<I', fw, len(fw) - 16)[0]
    assert footer_type == 4, f"Bad footer type: {footer_type}"

    # 1. Patch the dispatch hook point (ITCM 0x1094: ubfx → B.W 0x30000)
    info = find_block_for_addr(fw, PATCH_ADDR)
    assert info, f"Cannot find block for ITCM 0x{PATCH_ADDR:X}"
    bidx, boff, bbase, doff = info

    # Verify original instruction
    orig = fw[boff + 16 + doff:boff + 16 + doff + 4]
    expected_ubfx = bytes([0xC0, 0xF3, 0x0E, 0x00])
    assert orig == expected_ubfx, f"Expected ubfx at 0x{PATCH_ADDR:X}, got {orig.hex()}"

    patch_bytes = encode_branch(PATCH_ADDR, HOOK_ADDR)
    patch_block(fw, boff, doff, patch_bytes)
    print(f"Patched ITCM 0x{PATCH_ADDR:X}: ubfx → B.W 0x{HOOK_ADDR:X} (block {bidx})")

    # 2. Patch firmware version (ITCM 0x01DC8: 0x0702091b → custom)
    info_ver = find_block_for_addr(fw, VERSION_ADDR)
    assert info_ver, f"Cannot find block for ITCM 0x{VERSION_ADDR:X}"
    vidx, voff, vbase, vdoff = info_ver

    orig_ver = struct.unpack_from('<I', fw, voff + 16 + vdoff)[0]
    assert orig_ver == 0x0702091B, f"Expected 0x0702091B at 0x{VERSION_ADDR:X}, got 0x{orig_ver:08X}"

    patch_block(fw, voff, vdoff, struct.pack('<I', CUSTOM_VERSION))
    print(f"Patched ITCM 0x{VERSION_ADDR:X}: version 0x{orig_ver:08X} → 0x{CUSTOM_VERSION:08X} (block {vidx})")

    # 2.5. Patch the RX multicast bypass hook point
    # ITCM 0x668A: ldrh r1,[r6,#2] + lsls r1,r1,#17 + bpl 0x6710 → B.W 0x30030 + NOP
    info_rx = find_block_for_addr(fw, RX_PATCH_ADDR)
    assert info_rx, f"Cannot find block for ITCM 0x{RX_PATCH_ADDR:X}"
    rxidx, rxoff, rxbase, rxdoff = info_rx

    # Verify original 6 bytes: 71 88 49 04 3f d5
    orig_rx = fw[rxoff + 16 + rxdoff:rxoff + 16 + rxdoff + 6]
    expected_rx = bytes([0x71, 0x88, 0x49, 0x04, 0x3f, 0xd5])
    assert orig_rx == expected_rx, \
        f"Expected ldrh+lsls+bpl at 0x{RX_PATCH_ADDR:X}, got {orig_rx.hex()}"

    # Patch: B.W 0x30030 (4 bytes) + NOP (2 bytes)
    rx_patch = encode_branch(RX_PATCH_ADDR, RX_HOOK_ADDR) + struct.pack('<H', 0xBF00)
    patch_block(fw, rxoff, rxdoff, rx_patch)
    print(f"Patched ITCM 0x{RX_PATCH_ADDR:X}: ldrh+lsls+bpl → B.W 0x{RX_HOOK_ADDR:X}+NOP (block {rxidx})")

    # 3. Build hook block at ITCM 0x30000
    if hook_bin:
        hook_data = hook_bin + b'\x00\xBF' * ((508 - len(hook_bin)) // 2)
        if len(hook_data) < 508:
            hook_data += b'\x00' * (508 - len(hook_data))
        hook_data = hook_data[:508]
    else:
        hook_data = build_default_hook()

    hook_block = make_block(HOOK_ADDR, hook_data)
    assert crc32_mpeg2(hook_block[:16]) == 0
    assert crc32_mpeg2(hook_block[16:]) == 0
    print(f"Built hook block at ITCM 0x{HOOK_ADDR:X} ({len(hook_data)} bytes code)")

    # 4. Assemble: stock (minus footer) + hook block + footer
    footer = fw[-16:]
    output = bytes(fw[:-16]) + hook_block + footer

    with open(output_path, 'wb') as f:
        f.write(output)

    print(f"\nOutput: {output_path} ({len(output)} bytes)")
    print(f"  Stock init: fully intact (BBP, PHY, radio)")
    print(f"  Hook A: ITCM 0x{HOOK_ADDR:X} (hostcmd counter)")
    print(f"  Hook B: ITCM 0x{RX_HOOK_ADDR:X} (RX multicast bypass)")
    print(f"  Version: 0x{CUSTOM_VERSION:08X}")


if __name__ == '__main__':
    main()
