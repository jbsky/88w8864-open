/* rf_leaf2.S - more 88W8864 radio helpers (open-source, stock equivalents).
 *
 *   cau_read_m4(reg)      0xE7DC  bus mode 4 read
 *   cau_table(tbl)        0xE578  cau_write each (reg, val) u16 pair until (0xFF, 0xFF)
 *   rf_cau_tbl1(st)       0x12228 cau_table(0x19D6A); if [0x18778] cau_write(0x5D4, 4)
 *   cau_x04_cycle()       0x10E48 0xA04 |= 0xF; 0xA04..0xD04 &= ~0x20; then |= 0x10
 *   cau_x04_nibble(v)     0x10972 regfile 0x7F bits7:4 = v; 0xA04..0xD04 = (r4 & ~0x2F) | v
 *   m4_2b_bit1(on)        0x122BC mode-4 reg 0x2B bit1 = on
 * Thumb, ARMv5TE; needs cau.S, rf_leaf.S, pll_relock.S.
 */
    .syntax unified
    .thumb

    .text
    .align 2

    .global cau_read_m4
    .thumb_func
cau_read_m4:
    push {r4, lr}
    movs r4, r0
    movs r0, #4
    bl  cau_mode
    ldr r0, =0xB0000224
    str r4, [r0, #4]
    ldr r0, [r0]
    lsls r4, r0, #24
    lsrs r4, r4, #24
    bl  cau_wait
    movs r0, r4
    pop {r4, pc}

    .global cau_table
    .thumb_func
cau_table:
    push {r4, lr}
    movs r4, r0
1:  ldrh r0, [r4]
    ldrh r1, [r4, #2]
    adds r4, r4, #4
    cmp r0, #0xFF
    bne 2f
    cmp r1, #0xFF
    beq 3f
2:  bl  cau_write
    b   1b
3:  pop {r4, pc}

    .global rf_cau_tbl1
    .thumb_func
rf_cau_tbl1:
    push {r4, lr}
    ldr r0, =0x19D6A
    bl  cau_table
    ldr r0, =0x18778
    ldr r0, [r0]
    cmp r0, #0
    beq 1f
    ldr r0, =0x5D4
    movs r1, #4
    bl  cau_write
1:  pop {r4, pc}

    .global cau_x04_cycle
    .thumb_func
cau_x04_cycle:
    push {r4, lr}
    ldr r0, =0xA04
    movs r1, #0xF
    bl  cau_orr8
    movs r0, #0x04
    movs r1, #0x20
    bl  cau_bic_chains
    movs r0, #0x04
    movs r1, #0x10
    bl  cau_orr_chains
    pop {r4, pc}

    .global cau_x04_nibble
    .thumb_func
cau_x04_nibble:
    push {r4, r5, r6, lr}
    movs r4, #0xF
    ands r4, r0                      /* v & 0xF */
    movs r0, #0x7F
    bl  rf_rd
    movs r1, #0xF0
    bics r0, r1
    lsls r1, r4, #4
    orrs r1, r0
    movs r0, #0x7F
    bl  rf_wr
    movs r0, #4
    bl  cau_read
    movs r1, #0x2F
    bics r0, r1
    orrs r4, r0
    ldr r5, =0xA04
1:  movs r0, r5
    movs r1, r4
    bl  cau_write
    movs r0, #1
    lsls r0, r0, #8
    adds r5, r5, r0
    ldr r0, =0xE04
    cmp r5, r0
    blo 1b
    pop {r4, r5, r6, pc}

    .global m4_2b_bit1
    .thumb_func
m4_2b_bit1:
    push {r4, lr}
    movs r4, r0
    movs r0, #0x2B
    bl  cau_read_m4
    movs r1, #2
    cmp r4, #1
    bne 1f
    orrs r1, r0
    b   2f
1:  bics r0, r1
    movs r1, r0
2:  lsls r1, r1, #24
    lsrs r1, r1, #24
    movs r0, #0x2B
    bl  cau_write_m4
    pop {r4, pc}

    .ltorg
