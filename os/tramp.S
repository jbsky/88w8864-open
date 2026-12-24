/* tramp.S - RTOS timer callback trampoline (stock 0xA5C), open-source.
 * The ROM timer calls it with the timer record: r0 = record[0] (input),
 * r1 = record[3], jump to the handler record[2]. */
    .syntax unified
    .arch armv7-r
    .thumb
    .section .text.tmr_tramp,"ax",%progbits
    .global tmr_tramp
    .thumb_func
tmr_tramp:
    ldr r2, [r0]
    ldrd r3, r1, [r0, #8]
    mov r0, r2
    bx r3
