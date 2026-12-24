/* pll_relock.S - 88W8864 RF/SoC PLL re-lock after the second radio init pass.
 *
 * Open-source re-implementation of the required core of stock FUNC 0xDD54
 * (see PLL_LOCK_BISECTION.md): without it the SoC reference PLL status
 * 0x800020AC stays 0 and both radios are deaf - exactly the jbs0 failure.
 * Built on cau.S.  Thumb, ARMv5TE.
 *
 *   rf_pll_relock()   the 0xDD54 core; returns 0
 *
 * Pieces (stock equivalents):
 *   pll_relock        0xC142  MAC/CAU/regfile setup, poll CAU xB2 bit6 on all
 *                             chains, then 0xA02 |= 2
 *   chain_bits76(v)   0x118F8 CAU 0xA07..0xD07 bits 7:6 = v
 *   clkgate_on/off    0x10EA8 / 0x10EC8  (0x9000B010, 0x9000B0E0)
 *   all_chains(r, m)  0x10742 1 if (CAU 0x{A..D}00|r & m) on every chain
 *   cau_write_m4      0xE7F6  bus mode 4 write
 *   rf_rd / rf_wr     0x105B0 / 0x105BA  regfile 0xA0004000[idx]
 *   delay(n)          0x16C24 busy loop
 */
    .syntax unified
    .thumb

    .equ REGFILE,  0xA0004000
    .equ MAC_A300, 0x8000A300
    .equ MAC_A824, 0x8000A824
    .equ MAC_A828, 0x8000A828
    .equ MAC_A924, 0x8000A924
    .equ CLKG,     0x9000B000

    .text
    .align 2

/* rf_rd(r0 = idx) -> r0 (byte) */
    .global rf_rd
    .thumb_func
rf_rd:
    ldr r1, =REGFILE
    lsls r0, r0, #2
    ldr r0, [r1, r0]
    lsls r0, r0, #24
    lsrs r0, r0, #24
    bx lr

/* rf_wr(r0 = idx, r1 = val) */
    .global rf_wr
    .thumb_func
rf_wr:
    ldr r2, =REGFILE
    lsls r0, r0, #2
    str r1, [r2, r0]
    bx lr

/* delay(r0 = n): same busy loop as stock (20*n iterations) */
    .global delay
    .thumb_func
delay:
    lsls r1, r0, #2
    adds r1, r1, r0
    lsls r1, r1, #2
1:  movs r0, r1
    subs r1, r1, #1
    bne 1b
    bx lr

/* cau_write_m4(r0 = addr, r1 = val): bus mode 4 write */
    .global cau_write_m4
    .thumb_func
cau_write_m4:
    push {r4, r5, r6, lr}
    movs r4, r0
    movs r5, r1
    movs r0, #4
    bl  cau_mode
    ldr r0, =0xB0000224
    str r4, [r0, #4]
    str r5, [r0]
    bl  cau_wait
    pop {r4, r5, r6, pc}

/* all_chains(r0 = reg low, r1 = mask) -> r0 = 1 if set on chains A..D */
    .thumb_func
all_chains:
    push {r4, r5, r6, r7, lr}
    movs r7, r0
    movs r6, r1
    movs r5, r1
    movs r4, #0
1:  movs r0, #0xA
    adds r0, r0, r4
    lsls r0, r0, #8
    orrs r0, r7
    bl  cau_read
    ands r0, r6
    ands r5, r0
    adds r4, r4, #1
    cmp r4, #4
    blo 1b
    movs r0, #0
    cmp r5, #0
    beq 2f
    movs r0, #1
2:  pop {r4, r5, r6, r7, pc}

/* chain_bits76(r0 = v): CAU 0xA07/0xB07/0xC07/0xD07 bits 7:6 = v & 3 */
    .global chain_bits76
    .thumb_func
chain_bits76:
    push {r4, r5, r6, lr}
    movs r4, #3
    ands r4, r0
    lsls r4, r4, #6
    ldr r5, =0xA07
1:  movs r0, r5
    bl  cau_read
    movs r1, #0xC0
    bics r0, r1
    orrs r0, r4
    movs r1, r0
    movs r0, r5
    bl  cau_write
    movs r0, #1
    lsls r0, r0, #8
    adds r5, r5, r0
    ldr r0, =0xE07
    cmp r5, r0
    blo 1b
    pop {r4, r5, r6, pc}

/* write v to CAU 0xA0x..0xD0x (r0 = low reg, r1 = val) */
    .thumb_func
cau_write_chains:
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

/* cau_orr(r0 = reg, r1 = bits) */
    .thumb_func
cau_orr:
    push {r4, r5, r6, lr}
    movs r4, r0
    movs r5, r1
    bl  cau_read
    orrs r0, r5
    movs r1, r0
    movs r0, r4
    bl  cau_write
    pop {r4, r5, r6, pc}

/* clkgate_on / clkgate_off (stock 0x10EA8 / 0x10EC8) */
    .global clkgate_on
    .thumb_func
clkgate_on:
    ldr r0, =CLKG
    ldr r1, [r0, #0x10]
    ldr r2, =0x3FC00
    bics r1, r2
    ldr r2, =0x2E800
    orrs r1, r2
    str r1, [r0, #0x10]
    adds r0, #0xE0
    ldr r1, [r0]
    movs r2, #0xF
    bics r1, r2
    movs r2, #0xE
    orrs r1, r2
    str r1, [r0]
    bx lr

    .global clkgate_off
    .thumb_func
clkgate_off:
    ldr r0, =CLKG
    ldr r1, [r0, #0x10]
    ldr r2, =0x3FC00
    bics r1, r2
    str r1, [r0, #0x10]
    adds r0, #0xE0
    ldr r1, [r0]
    movs r2, #0xFF
    bics r1, r2
    str r1, [r0]
    bx lr

/* pll_relock (stock 0xC142) */
    .global pll_relock
    .thumb_func
pll_relock:
    push {r4, lr}
    ldr r4, =MAC_A924
    ldr r0, [r4]
    ldr r1, =0x10000000
    orrs r0, r1
    str r0, [r4]
    ldr r0, [r4]
    ldr r1, =0x1000
    bics r0, r1
    str r0, [r4]
    ldr r4, =MAC_A824
    ldr r0, [r4]
    ldr r1, =0x600
    orrs r0, r1
    str r0, [r4]
    ldr r0, [r4, #4]                 /* 0x8000A828 */
    movs r1, #0x18
    bics r0, r1
    str r0, [r4, #4]
    movs r0, #0x06
    movs r1, #0x38
    bl  cau_write_chains             /* 0xA06..0xD06 = 0x38 */
    movs r0, #0x04
    movs r1, #0xFF
    bl  cau_write_chains             /* 0xA04..0xD04 = 0xFF */
    ldr r0, =0x288
    movs r1, #0
    bl  rf_wr
    ldr r0, =0x28B
    movs r1, #0
    bl  rf_wr
    ldr r0, =0x28C
    movs r1, #0xC0
    bl  rf_wr
    movs r0, #0x3A
    movs r1, #0x53
    bl  cau_write_m4
    ldr r0, =0x580
    movs r1, #1
    bl  rf_wr
    ldr r4, =0x102
1:  movs r0, r4                      /* 0x102, 0x202, 0x302, 0x402 = 2 */
    movs r1, #2
    bl  cau_write
    movs r0, #1
    lsls r0, r0, #8
    adds r4, r4, r0
    ldr r0, =0x502
    cmp r4, r0
    blo 1b
    ldr r0, =0xA02
    movs r1, #0x10
    bl  cau_orr
    ldr r4, =0x100000                /* bounded wait (stock: unbounded) */
2:  movs r0, #0xB2                   /* wait: bit6 of xB2 on every chain */
    movs r1, #0x40
    bl  all_chains
    cmp r0, #0
    bne 3f
    subs r4, r4, #1
    bne 2b
3:
    ldr r0, =0xA02
    movs r1, #2
    bl  cau_orr
    pop {r4, pc}

/* rf_pll_relock (required core of stock 0xDD54) -> r0 = 0 */
    .global rf_pll_relock
    .thumb_func
rf_pll_relock:
    push {r4, lr}
    movs r0, #0x2A                   /* regfile 0x2A bit3 pulse */
    bl  rf_rd
    movs r1, #8
    orrs r1, r0
    movs r0, #0x2A
    bl  rf_wr
    ldr r0, =100000
    bl  delay
    movs r0, #0x2A
    bl  rf_rd
    movs r1, #0xF7
    ands r1, r0
    movs r0, #0x2A
    bl  rf_wr
    movs r0, #2                      /* CAU 2 &= ~0x10 */
    bl  cau_read
    movs r1, #0x10
    bics r0, r1
    movs r1, r0
    movs r0, #2
    bl  cau_write
    movs r0, #3
    bl  chain_bits76
    bl  pll_relock
    ldr r0, =0xA07
    bl  cau_read
    ldr r0, =0xB07
    bl  cau_read
    bl  clkgate_on
    movs r0, #1
    bl  chain_bits76
    bl  clkgate_off
    ldr r4, =MAC_A828                /* tail */
    ldr r0, [r4]
    movs r1, #0x18
    orrs r0, r1
    str r0, [r4]
    movs r0, #6
    movs r1, #0x3B
    bl  cau_write
    movs r0, #6
    movs r1, #3
    bl  cau_write
    ldr r4, =MAC_A824
    ldr r0, [r4]
    ldr r1, =0x600
    bics r0, r1
    str r0, [r4]
    ldr r4, =MAC_A924
    ldr r0, [r4]
    ldr r1, =0x10000000
    bics r0, r1
    str r0, [r4]
    ldr r4, =MAC_A300
    ldr r0, [r4]
    movs r1, #8
    orrs r0, r1
    str r0, [r4]
    movs r0, #6
    movs r1, #0
    bl  cau_write
    movs r0, #0
    pop {r4, pc}

    .ltorg
