/* rf_pass.S - 88W8864 radio init passes (open-source, stock equivalents).
 *
 *   rf_pass1(st)   stock 0xCAC8: first PLL lock pass (sets the SoC PLL status
 *                  that 0x11E5E then clears and rf_pll_relock sets again)
 * Thumb, ARMv5TE; needs cau.S, pll_relock.S, rf_leaf.S, rf_save.c.
 */
    .syntax unified
    .thumb

    .macro SCALL addr
    ldr r7, =(\addr | 1)
    blx r7
    .endm

    .equ MAC_A300, 0x8000A300

    .text
    .align 2

/* write val to CAU 0xA06..0xD06 (r1 = val) */
    .thumb_func
x06_chains:
    movs r0, #0x06
    b   cau_write_x                  /* tail: (lo, val) on chains A..D */

    .thumb_func
cau_write_x:
    push {r4, r5, r6, lr}
    movs r5, r1
    movs r4, #0xA
    lsls r4, r4, #8
    orrs r4, r0
1:  movs r0, r4
    movs r1, r5
    bl  cau_write
    movs r0, #1
    lsls r0, r0, #8
    adds r4, r4, r0
    lsrs r0, r4, #8
    cmp r0, #0xE
    blo 1b
    pop {r4, r5, r6, pc}

    .global rf_pass1
    .thumb_func
rf_pass1:
    push {r4, r5, r6, r7, lr}
    movs r5, r0
    movs r1, #1
    bl  rf_pll_gate
    ldr r0, =100000
    bl  delay
    movs r0, r5
    movs r1, #0
    bl  rf_pll_gate
    ldr r0, =100000
    bl  delay
    ldr r0, =0xA02
    movs r1, #0x10
    bl  cau_bic
    bl  rf_save
    movs r0, #3
    bl  chain_bits76
    bl  pll_relock
    bl  clkgate_on
    movs r0, r5
    movs r1, #1
    movs r2, #0x24
    bl  rf_cal1
    movs r0, #1
    bl  chain_bits76
    bl  clkgate_off
    ldr r4, =MAC_A300
    ldr r1, =0x528                   /* 0x8000A828 |= 0x18 */
    ldr r0, [r4, r1]
    movs r2, #0x18
    orrs r0, r2
    str r0, [r4, r1]
    movs r1, #0x3B
    bl  x06_chains
    movs r1, #3
    bl  x06_chains
    ldr r1, =0x524                   /* 0x8000A824 &= ~0x600 */
    ldr r0, [r4, r1]
    ldr r2, =0x600
    bics r0, r2
    str r0, [r4, r1]
    ldr r1, =0x624                   /* 0x8000A924 &= ~bit28 */
    ldr r0, [r4, r1]
    ldr r2, =0x10000000
    bics r0, r2
    str r0, [r4, r1]
    ldr r0, [r4]                     /* 0x8000A300 |= 8 */
    movs r2, #8
    orrs r0, r2
    str r0, [r4]
    movs r1, #0
    bl  x06_chains
    bl  rf_restore
    ldr r1, =0x18764                 /* flag 0x18778 = 1 (read by rf_cau_tbl1) */
    movs r0, #1
    str r0, [r1, #0x14]
    movs r0, #0
    pop {r4, r5, r6, r7, pc}

    .ltorg
