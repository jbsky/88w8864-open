/* rf_leaf.S - 88W8864 small radio helpers (open-source, stock equivalents).
 *
 *   cau_table_dual(tbl)      0xE92E  mode-5 table write, twice (SOC+0x48 bit7 0 then 1)
 *   rf_or(idx, bits)         0x10700 regfile[idx] = (regfile[idx] | bits) & 0xFF
 *   rf_bic(idx, bits)        0x10716 regfile[idx] &= ~bits
 *   rf_table(tbl)            0x105C2 regfile[idx] = val for each (idx, val) pair
 *   cau_bic(reg, bits)       0x1072A
 *   cau_orr8(reg, bits)      0x1216A (result masked to 8 bits)
 *   cau_orr_chains(lo, bits) 0x12182 cau_orr8 on 0xA00|lo .. 0xD00|lo
 *   cau_bic_chains(lo, bits) 0x121A6 cau_bic  on 0xA00|lo .. 0xD00|lo
 *   soc_pll_wait(st)         0x10CF4 wait SOC+0xAC bit0 (2000 tries); on
 *                                    timeout st->[0x124]++ ; returns 1/0
 * Tables are arrays of u16 pairs terminated by (0xFF, 0xFF).
 * Thumb, ARMv5TE; needs cau.S and pll_relock.S (delay).
 */
    .syntax unified
    .thumb
    .equ REGFILE,  0xA0004000
    .equ SOC_BASE, 0x80002000

    .text
    .align 2

    .global cau_table_dual
    .thumb_func
cau_table_dual:
    push {r4, r5, r6, r7, lr}
    movs r6, r0                      /* table */
    movs r0, #5
    bl  cau_mode
    ldr r7, =SOC_BASE
    ldr r0, [r7, #0x48]
    movs r1, #0x80
    bics r0, r1
    str r0, [r7, #0x48]
    movs r5, #0
1:  movs r4, r6
2:  ldrh r0, [r4]
    ldrh r2, [r4, #2]
    adds r4, r4, #4
    cmp r0, #0xFF
    bne 3f
    cmp r2, #0xFF
    beq 4f
3:  ldr r1, =0xB0000224
    str r0, [r1, #4]                 /* address */
    str r2, [r1]                     /* data */
    bl  cau_wait
    b   2b
4:  ldr r0, [r7, #0x48]
    movs r1, #0x80
    orrs r0, r1
    str r0, [r7, #0x48]
    adds r5, r5, #1
    cmp r5, #2
    blo 1b
    ldr r0, [r7, #0x48]
    movs r1, #0x80
    bics r0, r1
    str r0, [r7, #0x48]
    bl  cau_wait
    pop {r4, r5, r6, r7, pc}

    .global rf_or
    .thumb_func
rf_or:
    ldr r2, =REGFILE
    lsls r0, r0, #2
    ldr r3, [r2, r0]
    orrs r3, r1
    lsls r3, r3, #24
    lsrs r3, r3, #24
    str r3, [r2, r0]
    bx lr

    .global rf_bic
    .thumb_func
rf_bic:
    ldr r2, =REGFILE
    lsls r0, r0, #2
    ldr r3, [r2, r0]
    lsls r3, r3, #24                 /* stock reads through rf_rd (uxtb) */
    lsrs r3, r3, #24
    bics r3, r1
    str r3, [r2, r0]
    bx lr

    .global rf_table
    .thumb_func
rf_table:
    ldr r3, =REGFILE
1:  ldrh r1, [r0]
    ldrh r2, [r0, #2]
    adds r0, r0, #4
    cmp r1, #0xFF
    bne 2f
    cmp r2, #0xFF
    beq 3f
2:  lsls r1, r1, #2
    str r2, [r3, r1]
    b   1b
3:  bx lr

    .global cau_bic
    .thumb_func
cau_bic:
    push {r4, r5, r6, lr}
    movs r4, r0
    movs r5, r1
    bl  cau_read
    bics r0, r5
    movs r1, r0
    movs r0, r4
    bl  cau_write
    pop {r4, r5, r6, pc}

    .global cau_orr8
    .thumb_func
cau_orr8:
    push {r4, r5, r6, lr}
    movs r4, r0
    movs r5, r1
    bl  cau_read
    orrs r0, r5
    lsls r1, r0, #24
    lsrs r1, r1, #24
    movs r0, r4
    bl  cau_write
    pop {r4, r5, r6, pc}

    .global cau_orr_chains
    .thumb_func
cau_orr_chains:
    push {r4, r5, r6, r7, lr}
    movs r5, r0
    movs r7, r1
    movs r4, #0
1:  movs r0, #0xA
    adds r0, r0, r4
    lsls r0, r0, #8
    orrs r0, r5
    movs r1, r7
    bl  cau_orr8
    adds r4, r4, #1
    cmp r4, #4
    blo 1b
    pop {r4, r5, r6, r7, pc}

    .global cau_bic_chains
    .thumb_func
cau_bic_chains:
    push {r4, r5, r6, r7, lr}
    movs r5, r0
    movs r7, r1
    movs r4, #0
1:  movs r0, #0xA
    adds r0, r0, r4
    lsls r0, r0, #8
    orrs r0, r5
    movs r1, r7
    bl  cau_bic
    adds r4, r4, #1
    cmp r4, #4
    blo 1b
    pop {r4, r5, r6, r7, pc}

    .global soc_pll_wait
    .thumb_func
soc_pll_wait:
    push {r4, r5, r6, lr}
    movs r5, r0
    movs r0, #10
    bl  delay
    ldr r4, =2000
    b   2f
2:  subs r4, r4, #1
    bhs 3f
    ldr r1, =0x124
    ldr r0, [r5, r1]
    adds r0, r0, #1
    str r0, [r5, r1]
    movs r0, #0
    pop {r4, r5, r6, pc}
3:  movs r0, #1
    bl  delay
    ldr r1, =SOC_BASE + 0xAC
    ldr r0, [r1]
    lsls r0, r0, #31
    beq 2b
    movs r0, #1
    pop {r4, r5, r6, pc}

    .ltorg
