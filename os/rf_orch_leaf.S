/* rf_orch.S - 88W8864 radio bring-up orchestrator (stock FUNC 0x11F7E).
 *
 * Progressive replacement: same sequence as stock 0x11F7E (called once from
 * the clock/radio orchestrator 0xE292 at boot).  Steps already ported are
 * called in open-source form (delay, regfile, clock gates, chain bits,
 * PLL re-lock); the others still call stock code through SCALL until they
 * are ported.  Thumb, ARMv5TE.
 *
 *   rf_orch(r0 = radio state struct, stock 0x1E758)
 */
    .syntax unified
    .thumb

    .macro SCALL addr                /* call a stock function (Thumb) */
    ldr r7, =(\addr | 1)
    blx r7
    .endm

    .text
    .align 2
    .global rf_orch
    .thumb_func
rf_orch:
    push {r4, r5, r6, r7, lr}
    movs r4, r0
    ldr r1, =0xDC                    /* struct + 0xDC: init sub-state */
    adds r1, r1, r4
    movs r0, #0
    str r0, [r1, #4]
    movs r0, #0x24
    str r0, [r1]
    str r0, [r1, #0x44]
    movs r0, #1
    str r0, [r1, #8]
    movs r0, #0
    str r0, [r1, #12]

    ldr r0, =0x1A9FA                 /* first dual-pass table */
    bl  cau_table_dual
    ldr r1, =0x8000A824
    ldr r0, [r1, #4]                 /* 0x8000A828 &= ~0x403 */
    ldr r2, =0x403
    bics r0, r2
    str r0, [r1, #4]
    ldr r0, [r1]                     /* 0x8000A824 |= 0x800000C0 */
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
    movs r2, #0
    bl  rf_chsel
    movs r6, r0
    movs r0, r4
    bl  rf_cau_tbl1
    movs r0, r4
    movs r1, r6
    bl  rf_cau_sel
    ldr r1, =0x8000A824              /* 0x8000A824 &= ~0x800000C0 */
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
    ldr r0, =0xE4                    /* 0x8000A2D0 = band ? 0x6808 : 0xA808, |= 8 */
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
    ldr r0, =0x288                   /* save regfile 0x288, zero it */
    bl  rf_rd
    movs r5, r0
    ldr r1, =0xA0004A20
    movs r0, #0
    str r0, [r1]
    movs r0, r4
    bl  rf_pass1
    movs r0, r4
    bl  rf_pass2
    movs r0, r4
    bl  rf_pll_relock                /* open-source 0xDD54 core */
    ldr r6, =0xA07                   /* 0x1072A(0xA07..0xD07, 1) */
2:  movs r0, r6
    movs r1, #1
    bl  cau_bic
    movs r0, #1
    lsls r0, r0, #8
    adds r6, r6, r0
    ldr r0, =0xE07
    cmp r6, r0
    blo 2b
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
    ldr r1, =0xA0004A20              /* restore regfile 0x288 */
    str r5, [r1]
    movs r0, #1
    bl  chain_bits76
    bl  clkgate_off
    pop {r4, r5, r6, r7, pc}

    .ltorg
