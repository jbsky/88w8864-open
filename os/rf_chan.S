/* rf_chan.S - 88W8864 channel-set radio sequence (stock 0x10F38), open-source.
 *
 *   rf_chan(st) -> 1   called from the SET_RF_CHANNEL path (stock 0x117EE).
 *   Picks the band from st->freq ([0xE0], >= 40000 = 5 GHz -> [0xE4] = 1),
 *   then the same bring-up steps as the boot passes, with the per-band
 *   callbacks stored in the state struct ([0x100] [0x104] [0x108] [0x10C]
 *   [0x118]) and the boot ROM memset (0xFFFF782C) for st+0x128.
 * Thumb, ARMv5TE; needs cau.S, pll_relock.S, rf_leaf.S, rf_leaf2.S.
 */
    .syntax unified
    .thumb

    .macro SCALL addr
    ldr r7, =(\addr | 1)
    blx r7
    .endm
    .macro CB off                    /* call st->callback at [r4 + off] */
    ldr r1, =\off
    ldr r1, [r4, r1]
    movs r0, r4
    blx r1
    .endm

    .text
    .align 2
    .global rf_chan
    .thumb_func
rf_chan:
    push {r4, r5, r6, r7, lr}
    sub sp, #8                       /* [sp] = band (r8 in stock), [sp+4] = r7 */
    movs r4, r0
    ldr r1, =0xE0
    ldr r0, [r4, r1]
    cmp r0, #0
    beq 2f
    ldr r1, =40000                   /* 0x9C40 */
    movs r2, #0
    cmp r0, r1
    blo 1f
    movs r2, #1
1:  ldr r1, =0xE4
    str r2, [r4, r1]
    movs r1, r2                      /* 0x12248(freq, band) */
    bl  rf_freq_idx
    b   3f
2:  ldr r1, =0xDC
    ldr r0, [r4, r1]
3:  ldr r1, =0x120
    str r0, [r4, r1]
    ldr r1, =0xE4
    ldr r0, [r4, r1]
    str r0, [sp]                     /* band */
    adds r1, #4
    ldr r5, [r4, r1]                 /* [0xE8] */
    adds r1, #0x38
    ldr r0, [r4, r1]                 /* [0x120] */
    str r0, [sp, #4]
    ldr r0, =0x1A9FA
    cmp r5, #4
    bne 4f
    ldr r0, =0x1AA12
4:  bl  cau_table_dual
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
    CB  0x100
    ldr r3, =0xEC
    ldr r3, [r4, r3]
    movs r2, r5
    ldr r1, [sp]
    ldr r0, [sp, #4]
    bl  rf_chsel
    movs r5, r0
    CB  0x104
    movs r0, r4
    bl  rf_cau_tbl1
    movs r0, r4
    movs r1, r5
    bl  rf_cau_sel
    ldr r1, =0xFC
    ldr r0, [r4, r1]
    cmp r0, #0
    beq 5f
    CB  0x118
5:  CB  0x108
    ldr r0, =0x18A91
    ldrb r0, [r0]
    cmp r0, #0
    beq 6f
    movs r0, r4
    bl  rf_dpd_tbl
6:  CB  0x10C
    ldr r1, =0x8000A824
    ldr r0, [r1]
    ldr r2, =0x7FFFFF3F
    ands r0, r2
    str r0, [r1]
    bl  cau_x04_cycle
    ldr r0, [sp]
    bl  m4_2b_bit1
    ldr r0, [r4, #0x50]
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
    movs r1, r5
    bl  rf_pll_div
    movs r0, r4
    bl  soc_pll_wait
    bl  clkgate_off
    movs r0, #4
    movs r1, #0x10
    bl  cau_bic_chains
    ldr r0, =0xE4
    ldr r0, [r4, r0]
    ldr r1, =0xA808
    cmp r0, #0
    beq 7f
    ldr r1, =0x6808
7:  ldr r6, =0x8000A2D0
    str r1, [r6]
    ldr r0, =0x199                   /* regfile 0x199 |= 0x40 */
    bl  rf_rd
    movs r1, #0x40
    orrs r1, r0
    ldr r0, =0x199
    bl  rf_wr
    ldr r0, =0x128                   /* boot ROM memset(st+0x128, 0, 0x30)? */
    adds r0, r0, r4
    movs r1, #0x30
    ldr r7, =0xFFFF782C              /* ROM routine (ARM state: bit0 clear) */
    blx r7
    ldr r0, [r6]
    movs r1, #8
    orrs r0, r1
    str r0, [r6]
    movs r0, r4
    bl  rf_post
    ldr r0, [sp]
    bl  rf_bandclk
    movs r0, #1
    add sp, #8
    pop {r4, r5, r6, r7, pc}

    .ltorg
