/* rf_rxcfg.S - per band RF register tables (stock 0x105DC), open-source.
 *
 *   rf_rxcfg(st):
 *     st16[0xA] != 1 : regfile 0x37F = 0x29, regfile 0x508 = 4
 *     regfile table 0x19C7A (5 GHz) / 0x19C6E (2.4 GHz)
 *     st16[0x18] != 0: 5 GHz table 0x19D02; 2.4 GHz table 0x19CF6
 *                      (+ 0x19CFA when st16[0xA] == 1)
 *     table returned by the board callback st->cb[0x110](st), if any
 *     regfile 0x581 bits 2:0 = st[0xF0]; st[0xF4] == 0x30: regfile 0x70 = 0x64
 * Tables stay in the stock data area (documented register data).
 * Needs rf_table, rf_rd (rf_leaf.S, pll_relock.S).
 */
    .syntax unified
    .thumb
    .text
    .align 2
    .global rf_rxcfg
    .thumb_func
rf_rxcfg:
    push {r4, lr}
    movs r4, r0
    ldrh r0, [r4, #0xA]
    cmp r0, #1
    beq 1f
    ldr r1, =0xA0004DFC
    movs r0, #0x29
    str r0, [r1]
    ldr r1, =0xA0005420
    movs r0, #4
    str r0, [r1]
1:  ldr r0, =0x19C6E
    ldr r1, =0xE4
    ldr r1, [r4, r1]
    cmp r1, #0
    beq 2f
    ldr r0, =0x19C7A
2:  bl  rf_table
    ldrh r0, [r4, #0x18]
    cmp r0, #0
    beq 4f
    ldr r1, =0xE4
    ldr r1, [r4, r1]
    ldr r0, =0x19D02
    cmp r1, #0
    bne 3f
    ldr r0, =0x19CF6
    bl  rf_table
    ldrh r0, [r4, #0xA]
    cmp r0, #1
    bne 4f
    ldr r0, =0x19CFA
3:  bl  rf_table
4:  ldr r1, =0x110
    ldr r1, [r4, r1]
    movs r0, r4
    blx r1
    cmp r0, #0
    beq 5f
    bl  rf_table
5:  ldr r0, =0x581
    bl  rf_rd
    movs r1, #7
    bics r0, r1
    ldr r2, =0xF0
    ldr r2, [r4, r2]
    ands r2, r1
    orrs r2, r0
    ldr r1, =0xA0005604
    str r2, [r1]
    ldr r0, =0xF4
    ldr r0, [r4, r0]
    cmp r0, #0x30
    bne 6f
    ldr r1, =0xA00041C0
    movs r0, #0x64
    str r0, [r1]
6:  pop {r4, pc}

    .ltorg
