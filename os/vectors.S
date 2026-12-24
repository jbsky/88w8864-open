/* vectors.S - exception vectors and reset entry, open-source (stock 0x00-0x3F, 0x40 __main,
 * exception handlers 0x394-0x3B7).  Placed at ITCM 0x0, in the plaintext block.
 *
 * Reset: SVC stack at its final place, right above the FIQ / IRQ stacks (hooks.S), the data
 * (boot.c), then main (main.c), which never returns.  IRQ: the boot ROM's handler, which saves the context
 * and jumps to the IRQ hook (hooks.S).  Every other exception parks the core, as stock did.
 */
    .syntax unified
    .arm
    .section .text.vectors, "ax"

    .equ SVC_TOP,    0x308E0             @ = IRQ_TOP of hooks.S: (0x2FC30 + 0x434 + 4 + 0x438 + 0x440) & ~7
    .equ ROM_IRQ,    0xFFFF3C00

    .global os_vectors
os_vectors:
    b       os_reset                      @ reset
    b       os_park                       @ undefined instruction
    b       os_park                       @ SWI
    b       os_park                       @ prefetch abort
    b       os_park                       @ data abort
    b       os_park                       @ reserved
    ldr     pc, .Lrom_irq                 @ IRQ: boot ROM handler
    b       os_park                       @ FIQ
.Lrom_irq:
    .word   ROM_IRQ

    .global os_reset
    .type os_reset, %function
os_reset:
    ldr     sp, .Lsvc_top
    blx     os_boot                       @ data
    blx     os_main                       @ never returns; entered with SP = SVC_TOP as stock
os_park:
    b       os_park
.Lsvc_top:
    .word   SVC_TOP
    .size os_reset, . - os_reset
