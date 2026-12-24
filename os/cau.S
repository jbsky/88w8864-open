/* cau.S - 88W8864 CAU (RF/baseband control) register access, open-source.
 *
 * Clean-room re-implementation of the stock firmware's access layer
 * (stock 2c5b422c: mode select 0xE300, bus wait 0xE9D2, raw write 0xE3AA,
 * raw read 0xE390, page select 0xE3C4, read 0xE430, write 0xE494), from its
 * observed behaviour.  Thumb, ARMv5TE (no Thumb-2), AAPCS.
 *
 *   cau_read(reg)       -> r0 = 8-bit value
 *   cau_write(reg, val)
 *   cau_mode(mode)      bus mode 1..5 (1 = direct regfile port, used here)
 *
 * The current bus mode is kept in CAU_MODE_VAR.  While stock code still runs
 * next to this module it MUST be the stock variable (0x187A8) so both agree.
 *
 * Register map:
 *   0x80002048 bit6  serial/direct bus select (1 = direct, mode 1)
 *   0x800020A8 bit2  mode 4 (set) / mode 5 (clear)
 *   0xB0000200       TRIGGER
 *   0xB0000204       MODE   (mode1 0x358, mode2 0x54, mode3 0x82, mode4/5 0xB50)
 *   0xB000021C       status: busy while (& 0x1C7) != 0
 *   0xB0000224       data port (mode 1)
 *   0xB0000228       address port (mode 1)
 *
 * Address space seen by cau_read/cau_write:
 *   reg >= 0x8000      raw, written as-is (write only)
 *   reg >= 0x1100      page (reg>>8 & 0xF, sub = reg>>12) selected first, then reg & 0xFFF
 *   reg <= 0xFF        write: also mirrored to chains 2..4 via 0x2FE/0x2FF..0x4FE/0x4FF
 *   reg <  0x500       direct
 *   0x5xx              write: broadcast to 0x1xx..0x4xx
 *   0xAxx              direct, low byte
 *   0xBxx/0xCxx/0xDxx  via (chain+1)FE = index, (chain+1)FF = data
 */
    .syntax unified
    .thumb

    .equ CAU_BASE,   0xB0000000
    .equ SOC_BASE,   0x80002000
    .ifndef OS_DIAG                  /* SQRAM: bounded-poll diagnostics */
    .equ OS_DIAG, 0xC0006130
    .endif
    .ifndef CAU_MODE_VAR
    .equ CAU_MODE_VAR, 0x000187A8
    .endif

    .text
    .align 2

/* cau_wait: spin until the bus is idle.  Clobbers r0-r2. */
    .global cau_wait
    .thumb_func
cau_wait:
    .ifdef OS_BOUNDED
    push {r3, lr}
    ldr r3, =1000000
    .endif
    ldr r1, =CAU_BASE + 0x21C
    ldr r2, =0x1C7
1:  ldr r0, [r1]
    tst r0, r2
    .ifdef OS_BOUNDED
    beq 2f
    subs r3, r3, #1
    bne 1b
    ldr r1, =OS_DIAG                 /* timeout: site 8 */
    ldr r0, [r1]
    cmp r0, #0
    bne 3f
    movs r0, #8
    str r0, [r1]
3:  ldr r0, [r1, #4]
    adds r0, r0, #1
    str r0, [r1, #4]
2:  pop {r3, pc}
    .else
    bne 1b
    bx lr
    .endif

/* cau_mode(r0 = mode): select the bus mode if not already selected.
 * Clobbers r0-r3. */
    .global cau_mode
    .thumb_func
cau_mode:
    push {r4, lr}
    ldr r1, =CAU_MODE_VAR
    ldr r2, [r1]
    cmp r2, r0
    beq 9f
    str r0, [r1]
    ldr r1, =SOC_BASE
    ldr r2, =CAU_BASE + 0x200        /* r2 -> TRIGGER, MODE at +4 */
    cmp r0, #1
    bne 2f
    ldr r0, [r1, #0x48]
    movs r3, #0x40
    orrs r0, r3
    str r0, [r1, #0x48]
    ldr r0, =0x358
    b 7f
2:  cmp r0, #2
    bne 3f
    bl  bus_serial                   /* SOC+0x48 &= ~0x40 */
    movs r0, #0x54
7:  str r0, [r2, #4]                 /* MODE */
    movs r0, #0
    str r0, [r2]                     /* TRIGGER = 0 */
    b 9f
3:  cmp r0, #3
    bne 4f
    bl  bus_serial
    movs r0, #0x82
    str r0, [r2, #4]
    movs r0, #0xA
    str r0, [r2]                     /* TRIGGER = 0xA */
    b 9f
4:  cmp r0, #4
    beq 5f
    cmp r0, #5
    bne 9f
5:  movs r4, r0
    bl  bus_serial
    ldr r1, =SOC_BASE + 0xA8
    ldr r0, [r1]
    movs r3, #4
    cmp r4, #4
    bne 6f
    orrs r0, r3
    b 8f
6:  bics r0, r3
8:  str r0, [r1]
    ldr r0, =0xB50
    str r0, [r2, #4]
    movs r0, #1
    str r0, [r2]                     /* TRIGGER = 1 */
9:  pop {r4, pc}

/* bus_serial: SOC+0x48 &= ~0x40 (r1 = SOC_BASE).  Clobbers r0, r3. */
    .thumb_func
bus_serial:
    ldr r0, [r1, #0x48]
    movs r3, #0x40
    bics r0, r3
    str r0, [r1, #0x48]
    bx lr

/* cau_wr8(r0 = addr, r1 = val): mode 1 raw write.  Clobbers r0-r3. */
    .global cau_wr8
    .thumb_func
cau_wr8:
    push {r4, r5, r6, lr}
    movs r4, r0
    movs r5, r1
    movs r0, #1
    bl  cau_mode
    ldr r0, =CAU_BASE + 0x224
    str r4, [r0, #4]                 /* address port */
    str r5, [r0]                     /* data port */
    bl  cau_wait
    pop {r4, r5, r6, pc}

/* cau_rd8(r0 = addr) -> r0: mode 1 raw read.  Clobbers r1-r3. */
    .global cau_rd8
    .thumb_func
cau_rd8:
    push {r4, lr}
    movs r4, r0
    movs r0, #1
    bl  cau_mode
    ldr r0, =CAU_BASE + 0x224
    str r4, [r0, #4]
    ldr r0, [r0]
    lsls r4, r0, #24
    lsrs r4, r4, #24
    bl  cau_wait
    movs r0, r4
    pop {r4, pc}

/* cau_page(r0 = page, r1 = sub): page select for regs >= 0x1100. */
    .thumb_func
cau_page:
    push {r4, r5, r6, r7, lr}
    movs r4, r0
    cmp r1, #0
    bne 1f
    movs r1, #1
1:  subs r1, r1, #1
    lsls r7, r1, #30
    lsrs r7, r7, #26                 /* r7 = (sub-1 & 3) << 4 */
    movs r6, #3
    orrs r6, r7                      /* r6 = r7 | 3 */
    cmp r4, #5
    bne 4f
    movs r0, #0x11
    movs r1, r6
    bl  cau_wr8
    movs r4, #2
2:  lsls r5, r4, #8
    movs r0, #0xFE
    adds r0, r0, r5
    movs r1, #0x11
    bl  cau_wr8
    movs r0, #0xFF
    adds r0, r0, r5
    movs r1, r6
    bl  cau_wr8
    adds r4, r4, #1
    cmp r4, #4
    bls 2b
    b 9f
4:  bhi 9f                           /* page > 5: nothing */
    cmp r4, #1
    bne 5f
    movs r0, #0x11
    movs r1, r6
    bl  cau_wr8
    b 9f
5:  lsls r5, r4, #8
    movs r0, #0xFE
    adds r0, r0, r5
    movs r1, #0x11
    bl  cau_wr8
    movs r0, #0xFF
    adds r0, r0, r5
    movs r1, r6
    bl  cau_wr8
9:  pop {r4, r5, r6, r7, pc}

/* cau_read(r0 = reg) -> r0 (8-bit), 0 for unmapped regs. */
    .global cau_read
    .thumb_func
cau_read:
    push {r4, r5, r6, lr}
    movs r4, r0
    lsrs r5, r0, #8
    lsls r5, r5, #28
    lsrs r5, r5, #20                 /* r5 = reg & 0xF00 */
    ldr r1, =0x1100
    cmp r4, r1
    blo 1f
    lsrs r5, r5, #8                  /* page (as stock: r5 now shifted) */
    movs r0, r5
    lsrs r1, r4, #12
    bl  cau_page
    lsls r4, r4, #20
    lsrs r4, r4, #20                 /* reg & 0xFFF */
1:  ldr r1, =0x500
    cmp r4, r1
    bhs 2f
    movs r0, r4
    bl  cau_rd8
    b 9f
2:  ldr r1, =0xA00
    cmp r5, r1
    blo 8f
    subs r5, r5, r1
    lsls r0, r4, #24
    lsrs r0, r0, #24                 /* low byte */
    cmp r5, #0
    bne 4f
    bl  cau_rd8
    b 9f
4:  lsrs r1, r5, #8
    cmp r1, #1
    blo 8f
    cmp r1, #3
    bhi 8f
    lsls r1, r5, #24
    bne 8f                           /* only exact 0x100/0x200/0x300 */
    ldr r1, =0x100
    adds r5, r5, r1                  /* r5 = (chain+1) << 8 */
    movs r1, r0
    movs r0, #0xFE
    adds r0, r0, r5
    bl  cau_wr8
    movs r0, #0xFF
    adds r0, r0, r5
    bl  cau_rd8
    b 9f
8:  movs r0, #0
9:  pop {r4, r5, r6, pc}

/* cau_write(r0 = reg, r1 = val) */
    .global cau_write
    .thumb_func
cau_write:
    push {r4, r5, r6, r7, lr}
    movs r4, r0
    movs r7, r1
    lsrs r5, r0, #8
    lsls r5, r5, #28
    lsrs r5, r5, #20                 /* r5 = reg & 0xF00 */
    lsls r6, r0, #24
    lsrs r6, r6, #24                 /* r6 = reg & 0xFF */
    ldr r1, =0x8000
    cmp r4, r1
    bhs 20f                          /* raw */
    ldr r1, =0x1100
    cmp r4, r1
    blo 1f
    lsrs r5, r5, #8
    movs r0, r5
    lsrs r1, r4, #12
    bl  cau_page
    lsls r4, r4, #20
    lsrs r4, r4, #20
1:  cmp r4, #0xFF
    bhi 3f
    movs r0, r4                      /* reg <= 0xFF: direct + chains 2..4 */
    movs r1, r7
    bl  cau_wr8
    ldr r0, =0x2FE
    movs r1, r4
    bl  cau_wr8
    ldr r0, =0x2FF
    movs r1, r7
    bl  cau_wr8
    ldr r0, =0x3FE
    movs r1, r4
    bl  cau_wr8
    ldr r0, =0x3FF
    movs r1, r7
    bl  cau_wr8
    ldr r0, =0x4FE
    movs r1, r4
    bl  cau_wr8
    ldr r0, =0x4FF
    b 21f
3:  ldr r1, =0x500
    cmp r4, r1
    blo 20f                          /* < 0x500: direct */
    cmp r5, r1
    bne 4f
    movs r0, #1                      /* 0x5xx: broadcast to 0x1xx..0x4xx */
    lsls r0, r0, #8
    orrs r0, r6
    movs r1, r7
    bl  cau_wr8
    movs r0, #2
    lsls r0, r0, #8
    orrs r0, r6
    movs r1, r7
    bl  cau_wr8
    movs r0, #3
    lsls r0, r0, #8
    orrs r0, r6
    movs r1, r7
    bl  cau_wr8
    movs r0, #4
    lsls r0, r0, #8
    orrs r0, r6
    b 21f
4:  ldr r1, =0xA00
    cmp r5, r1
    blo 9f
    subs r5, r5, r1
    bne 5f
    movs r0, r6                      /* 0xAxx: low byte */
    b 21f
5:  lsls r1, r5, #24
    bne 9f
    lsrs r1, r5, #8
    cmp r1, #1
    blo 9f
    cmp r1, #3
    bhi 9f
    ldr r1, =0x100
    adds r5, r5, r1
    movs r0, #0xFE
    adds r0, r0, r5
    movs r1, r6
    bl  cau_wr8
    movs r0, #0xFF
    adds r0, r0, r5
    b 21f
20: movs r0, r4
21: movs r1, r7
    bl  cau_wr8
9:  pop {r4, r5, r6, r7, pc}

    .ltorg
