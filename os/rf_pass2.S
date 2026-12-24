/* rf_pass2.S - 88W8864 second radio init pass (stock 0x11E5E), open-source.
 *
 *   rf_pass2(st)  re-runs the first half of the 0x11F7E bring-up with the
 *                 second dual-pass table 0x1AA12 (VCO enable) and sub-state
 *                 [0xDC+0xC] = 4; leaves the SoC PLL status cleared, which
 *                 rf_pll_relock then sets again.
 * Thumb, ARMv5TE; needs cau.S, pll_relock.S, rf_leaf.S, rf_leaf2.S.
 */
    .syntax unified
    .thumb

    .macro SCALL addr
    ldr r7, =(\addr | 1)
    blx r7
    .endm

    .text
    .align 2
    .global rf_pass2
    .thumb_func
rf_pass2:
    push {r4, r5, r6, r7, lr}
    movs r4, r0
    ldr r1, =0xDC
    adds r1, r1, r4
    movs r0, #0x24
    str r0, [r1]
    str r0, [r1, #0x44]
    movs r0, #0
    str r0, [r1, #4]
    movs r0, #1
    str r0, [r1, #8]
    movs r0, #4
    str r0, [r1, #12]
    ldr r0, =0x1AA12
    bl  cau_table_dual
    ldr r1, =0x8000A824
    ldr r0, [r1, #4]
    ldr r2, =0x403
    bics r0, r2
    str r0, [r1, #4]
    ldr r0, [r1]
    ldr r2, =0x800000C0
    orrs r0, r2
    str r0, [r1]
    movs r0, #2
    movs r1, #0x80
    bl  rf_or
    movs r0, #1
    bl  delay
    movs r0, #2
    movs r1, #0x80
    bl  rf_bic
    movs r0, #1
    bl  delay
    ldr r0, =0x19A22
    bl  rf_table
    movs r0, r4
    bl  rf_rxcfg
    movs r0, r4
    bl  rf_bandcfg
    ldr r3, =0xEC
    ldr r3, [r4, r3]
    movs r0, #0x24
    movs r1, #1
    movs r2, #4
    bl  rf_chsel
    movs r6, r0
    movs r0, r4
    bl  rf_cau_tbl1
    movs r0, r4
    movs r1, r6
    bl  rf_cau_sel
    ldr r1, =0x8000A824
    ldr r0, [r1]
    ldr r2, =0x800000C0
    bics r0, r2
    str r0, [r1]
    bl  cau_x04_cycle
    movs r0, #1
    bl  m4_2b_bit1
    movs r0, #0xF
    bl  cau_x04_nibble
    movs r0, #4
    movs r1, #0x10
    bl  cau_orr_chains
    ldr r0, =0xB07
    movs r1, #2
    bl  cau_bic
    bl  clkgate_on
    movs r0, #7
    movs r1, #0x10
    bl  cau_orr_chains
    movs r0, r4
    movs r1, r6
    bl  rf_pll_div
    movs r0, r4
    bl  soc_pll_wait
    ldr r0, =0xA12
    movs r1, #0x80
    bl  cau_orr8
    bl  clkgate_off
    movs r0, #4
    movs r1, #0x10
    bl  cau_bic_chains
    ldr r0, =0xE4
    ldr r0, [r4, r0]
    ldr r1, =0xA808
    cmp r0, #0
    beq 1f
    ldr r1, =0x6808
1:  ldr r2, =0x8000A2D0
    str r1, [r2]
    ldr r0, [r2]
    movs r1, #8
    orrs r0, r1
    str r0, [r2]
    movs r0, r4
    bl  rf_post
    movs r0, #1
    bl  rf_bandclk
    ldr r0, =0x288
    bl  rf_rd
    ldr r1, =0xA0004A20
    movs r0, #0
    str r0, [r1]
    pop {r4, r5, r6, r7, pc}

    .ltorg
