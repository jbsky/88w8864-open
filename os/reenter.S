/* reenter.S - leave the firmware back into the boot ROM (stock ARM 0x40C,
 * reached through the armlink veneer 0x1867C): MPU, I- and D-cache off,
 * jump to the ROM reset entry 0xFFFF0000 (ARM state: bx to an even address).
 * Thumb-2 here, so no interworking veneer is needed.  Never returns. */
    .syntax unified
    .arch armv7-r
    .thumb
    .section .text.rom_reenter,"ax",%progbits
    .global rom_reenter
    .thumb_func
    .type rom_reenter, %function
rom_reenter:
    mrc p15, 0, r0, c1, c0, 0
    bic r0, r0, #1
    bic r0, r0, #0x1000
    bic r0, r0, #4
    mcr p15, 0, r0, c1, c0, 0
    ldr r9, =0xFFFF0000
    bx r9
    .ltorg
