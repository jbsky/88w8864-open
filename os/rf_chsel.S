/* rf_chsel.S - channel -> PLL/center channel selection (stock 0x10A10), open-source.
 *
 *   rf_chsel(ch, band, width, opt) -> channel
 *   band 0 (2.4 GHz): width 0 -> ch-1; opt 1 (secondary above) -> min(ch+1, 10);
 *                     else -> max(ch-3, 2)
 *   band 1 (5 GHz):   width 1 (40 MHz) / 4 (80 MHz) -> center channel of the
 *                     bonded block containing ch, from the block table below
 *                     (default 54 / 58 when ch is not a block channel);
 *                     any other width -> ch
 * Equivalence with stock checked over the full input grid by fwemu.py.
 */
    .syntax unified
    .thumb
    .text
    .align 2
    .global rf_chsel
    .thumb_func
rf_chsel:
    cmp r1, #0
    bne 5f
    cmp r2, #0
    bne 1f
    subs r0, r0, #1
    bx  lr
1:  cmp r3, #1
    bne 2f
    cmp r0, #9
    bhi 3f
    adds r0, r0, #1
    bx  lr
3:  movs r0, #10
    bx  lr
2:  cmp r0, #5
    blo 4f
    subs r0, r0, #3
    bx  lr
4:  movs r0, #2
    bx  lr
5:  push {r4, r5, r6, lr}
    ldr r4, =blk40
    movs r5, #0x36
    cmp r2, #1
    beq 6f
    ldr r4, =blk80
    movs r5, #0x3a
    cmp r2, #4
    beq 6f
    pop {r4, r5, r6, pc}             /* other widths: ch unchanged */
6:  ldrb r1, [r4]                    /* lo (0 = end of table) */
    cmp r1, #0
    beq 9f
    ldrb r2, [r4, #1]                /* hi */
    ldrb r3, [r4, #2]                /* block size in channels (power of 2) */
    adds r4, r4, #3
    cmp r0, r1
    blo 6b
    cmp r0, r2
    bhi 6b
    subs r6, r0, r1
    lsls r2, r6, #30                 /* not a 20 MHz channel of the block */
    bne 9f
    subs r2, r3, #1
    bics r6, r2
    adds r0, r1, r6                  /* first channel of the block */
    lsrs r3, r3, #1
    adds r0, r0, r3
    subs r0, r0, #2                  /* + size/2 - 2 = center */
    pop {r4, r5, r6, pc}
9:  movs r0, r5
    pop {r4, r5, r6, pc}

    .ltorg
blk40: .byte 36, 144, 8,  149, 177, 8,  184, 196, 8,  0
blk80: .byte 36, 144, 16, 149, 177, 16, 0
    .align 2
