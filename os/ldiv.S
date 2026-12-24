/* ldiv.S - 64-bit division entries (stock ARM 0x180C8 signed, 0x182E8 unsigned).
 * r0:r1 / r2:r3 -> quotient r0:r1, remainder r2:r3.  Signed: quotient sign =
 * sign(n) ^ sign(d), remainder sign = sign(n) (as stock).  Clobbers r0-r3, ip. */
    .syntax unified
    .arch armv6t2
    .thumb
    .text

    .global os_uldivmod
    .thumb_func
os_uldivmod:
    push {r4, lr}
    sub sp, #24
    add r4, sp, #8
    str r4, [sp]
    bl os_uldivmod_c
    ldmia r4, {r0, r1, r2, r3}
    add sp, #24
    pop {r4, pc}

    .global os_ldivmod
    .thumb_func
os_ldivmod:
    push {r4, lr}
    eor ip, r1, r3
    lsr ip, ip, #31             @ sign(q)
    lsr r4, r1, #31
    orr r4, ip, r4, lsl #1      @ r4 = sign(n) << 1 | sign(q)
    cmp r1, #0
    bge 1f
    rsbs r0, r0, #0
    sbc r1, r1, r1, lsl #1      @ r1 = -r1 - borrow
1:  cmp r3, #0
    bge 2f
    rsbs r2, r2, #0
    sbc r3, r3, r3, lsl #1
2:  bl os_uldivmod
    tst r4, #1                  @ quotient negative
    beq 3f
    rsbs r0, r0, #0
    sbc r1, r1, r1, lsl #1
3:  tst r4, #2                  @ remainder negative
    beq 4f
    rsbs r2, r2, #0
    sbc r3, r3, r3, lsl #1
4:  pop {r4, pc}
