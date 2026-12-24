/* rf_bandcfg.S - per band/width/channel RF setting (stock 0x10658), open-source.
 *
 *   rf_bandcfg(st): band = st[0xE4], width = st[0xE8], ch = st[0x120]
 *   picks a value v by channel range from the table of (band, width) and
 *   writes regfile 0xFB = v, regfile 0xF8 = 0x64 (2.4 GHz 40 MHz) or 0x66;
 *   channels past the last range of a table that has no default: no write.
 * Equivalence with stock checked by equiv.py (fwemu).
 */
    .syntax unified
    .thumb
    .text
    .align 2
    .global rf_bandcfg
    .thumb_func
rf_bandcfg:
    push {r4, lr}
    ldr r1, =0xE4
    adds r1, r1, r0
    ldr r2, [r1]                     /* band */
    ldr r3, [r1, #4]                 /* width */
    ldr r0, [r1, #0x3C]              /* channel (st+0x120) */
    movs r4, #0x66
    cmp r2, #0
    bne 3f
    cmp r3, #1
    bne 1f
    ldr r1, =t24_40
    movs r4, #0x64
    b   5f
1:  ldr r1, =t24
    b   5f
3:  ldr r1, =t5_80
    cmp r3, #4
    beq 5f
    ldr r1, =t5_40
    cmp r3, #1
    beq 5f
    ldr r1, =t5_20
    /* table: pairs (max_ch, value), ends with (0xFF, default) or (0, -) = no write */
5:  ldrb r2, [r1]
    ldrb r3, [r1, #1]
    adds r1, r1, #2
    cmp r2, #0
    beq 9f
    cmp r2, #0xFF
    beq 6f
    cmp r0, r2
    bhi 5b
6:  ldr r1, =0xA00043E0
    str r3, [r1, #0xC]               /* regfile 0xFB */
    str r4, [r1]                     /* regfile 0xF8 */
9:  pop {r4, pc}

    .ltorg
t24_40: .byte 11, 0xF3,  0, 0
t24:    .byte 9, 0x79,  0xFF, 0x7B
t5_80:  .byte 0x40, 0x06,  0x60, 0x0E,  0x8A, 0x16,  0xAB, 0x1F,  0xB5, 0x21,  0, 0
t5_40:  .byte 0x40, 0x83,  0x60, 0x86,  0x8E, 0x8C,  0xAF, 0x90,  0, 0
t5_20:  .byte 0x10, 0xBE,  0x40, 0xC2,  0x60, 0xC4,  0x90, 0xC6,  0xB5, 0xC8,  0xFF, 0xBE
    .align 2
