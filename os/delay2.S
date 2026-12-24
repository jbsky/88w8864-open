/* delay2.S - fixed busy loop, open-source (stock 0x16C34: 1000 iterations,
 * same instruction sequence so the same cycle count). */
    .syntax unified
    .arch armv6t2
    .thumb
    .text
    .global delay1k
    .thumb_func
delay1k:
    mov.w r0, #1000
1:  subs r0, r0, #1
    bcs 1b
    bx lr

