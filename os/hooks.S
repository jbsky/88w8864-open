/* hooks.S - the two ARM hooks the boot ROM kernel jumps to, open-source (stock 0x188, 0x3AC).
 * main (main.c) stores their addresses at [0x3FEF4] / [0x3FEFC] before entering the kernel.
 *
 * hook_cache_mmu (ROM calls it once, SVC mode, before the application entry; no stack used):
 *   MMU off, I-cache, D-cache (every set and way, geometry from CCSIDR) and TLBs invalidated,
 *   ARMv6 extended page tables (XP), TTBCR 0, TTBR0 = MMU_TABLE (outer/inner attributes 0x48);
 *   a flat 1 MB section map (descriptor 0x2: no cache, no buffer) with the cached / buffered
 *   sections of SECTIONS on top; all domains client; MMU on, high vectors off, I- and D-cache
 *   on, branch prediction on, auxiliary control bit 2; FIQ and IRQ mode stacks right after the
 *   zero-initialised data (FIQ r10 / r11 cleared); the ROM kernel's two stack words; the MAC
 *   interrupt controller's initial configuration.  Back in SVC mode.
 * hook_irq (ROM IRQ handler jumps here): the MAC interrupt dispatcher, then back into the ROM.
 */
    .syntax unified
    .arm
    .text

    .equ MMU_TABLE,  0xC00BC000          @ 16 KB, 4096 section descriptors
    .equ ZI_END,     0x2FC30             @ end of the zero-initialised data
    .equ FIQ_TOP,    (ZI_END + 0x434 + 4 + 0x438) & ~7
    .equ IRQ_TOP,    (FIQ_TOP + 0x440) & ~7
    .equ ROM_STACK,  0x3FEA4             @ ROM kernel: IRQ stack top, then first free byte
    .equ ROM_FREE,   0x3FE9C
    .equ MAC_IRQC,   0x90009000
    .equ MAC_IRQ,    0x90008000
    .equ ROM_IRQ_RET, 0xFFFF3C70

    .global hook_cache_mmu
    .type hook_cache_mmu, %function
hook_cache_mmu:
    mrc     p15, 0, r12, c1, c0, 0
    bic     r12, r12, #1                  @ MMU off
    mcr     p15, 0, r12, c1, c0, 0
    mov     r1, #0
    mcr     p15, 0, r1, c7, c5, 0         @ invalidate I-cache
    mrc     p15, 1, r2, c0, c0, 0         @ CCSIDR: NumSets - 1 in [21:13]
    lsl     r2, r2, #10                   @ (no ubfx: assembled for ARMv5TE)
    lsr     r2, r2, #23
    lsl     r2, r2, #5                    @ r2: set field of the last set
.Ldway:                                   @ r1: way << 30, 0..3; wraps to 0 after way 3
    mov     r3, #0                        @ r3: set << 5
.Ldset:
    orr     r0, r1, r3
    mcr     p15, 0, r0, c7, c6, 2         @ invalidate D-cache line by set/way
    cmp     r3, r2
    add     r3, r3, #32
    bne     .Ldset
    adds    r1, r1, #0x40000000
    bne     .Ldway
    mov     r0, #4                        @ (value ignored)
    mcr     p15, 0, r0, c8, c7, 0         @ invalidate TLBs
    mrc     p15, 0, r12, c1, c0, 0
    orr     r12, r12, #0x800000           @ XP: ARMv6 page tables
    mcr     p15, 0, r12, c1, c0, 0
    mcr     p15, 0, r1, c2, c0, 2         @ TTBCR = 0 (r1 wrapped to 0)
    ldr     r3, =MMU_TABLE
    orr     r0, r3, #0x48
    mcr     p15, 0, r0, c2, c0, 0         @ TTBR0
    mov     r0, #2                        @ flat map, uncached: (i << 20) | 2, i = 0..4095
    mov     r1, r3
.Lflat:
    str     r0, [r1], #4
    adds    r0, r0, #0x100000
    bcc     .Lflat
    adr     r2, .Lsections                @ special sections, by their own base address
.Lsect:
    ldr     r0, [r2], #4
    teq     r0, #0
    movne   r1, r0, lsr #20
    strne   r0, [r3, r1, lsl #2]
    bne     .Lsect
    mov     r0, #0x55                     @ DACR 0x55555555: every domain client
    orr     r0, r0, r0, lsl #8
    orr     r0, r0, r0, lsl #16
    mcr     p15, 0, r0, c3, c0, 0
    mrc     p15, 0, r12, c1, c0, 0
    orr     r12, r12, #1                  @ MMU on
    mcr     p15, 0, r12, c1, c0, 0
    mrc     p15, 0, r12, c1, c0, 0
    bic     r12, r12, #0x2000             @ low vectors
    mcr     p15, 0, r12, c1, c0, 0
    mrc     p15, 0, r12, c1, c0, 0
    orr     r12, r12, #4                  @ D-cache
    orr     r12, r12, #0x1000             @ I-cache
    mcr     p15, 0, r12, c1, c0, 0
    mrc     p15, 0, r12, c1, c0, 0
    orr     r12, r12, #0x800              @ branch prediction
    mcr     p15, 0, r12, c1, c0, 0
    mrc     p15, 0, r12, c1, c0, 1
    orr     r12, r12, #4
    mcr     p15, 0, r12, c1, c0, 1        @ auxiliary control
    ldr     r2, =IRQ_TOP
    msr     cpsr_c, #0x91                 @ FIQ, IRQ masked
    sub     sp, r2, #IRQ_TOP - FIQ_TOP
    mov     r11, #0
    mov     r10, r11
    msr     cpsr_c, #0x92                 @ IRQ, IRQ masked
    mov     sp, r2
    msr     cpsr_c, #0x93                 @ back to SVC, IRQ masked
    ldr     r3, =ROM_FREE
    str     r2, [r3, #ROM_STACK - ROM_FREE]
    add     r2, r2, #4
    str     r2, [r3]
    ldr     r3, =MAC_IRQC
    mov     r0, #10
    str     r0, [r3]
    add     r0, r0, #1
    str     r0, [r3, #0x10]
    mov     r0, #0
    str     r0, [r3, #0x24]
    mov     r0, #1
    str     r0, [r3, #0x28]
    sub     r3, r3, #MAC_IRQC - MAC_IRQ
    mov     r0, #0x10
    str     r0, [r3, #8]
    bx      lr
    .ltorg
.Lsections:                               @ base | attributes (C/B, AP, TEX), then 0
    .word   0x00001C0E                    @ ITCM / DTCM: cached, buffered
    .word   0x90002C02, 0x80002C02, 0xB0002C02, 0xA0002C02
    .word   0xC0001C02                    @ SQRAM
    .word   0xFFF01C0E                    @ boot ROM: cached, buffered
    .word   0xF0002C02, 0xD0001C02, 0xF2002C02
    .word   0
    .size hook_cache_mmu, . - hook_cache_mmu

    .global hook_irq
    .type hook_irq, %function
hook_irq:
    blx     irq_dispatch
    ldr     pc, =ROM_IRQ_RET
    .ltorg
    .size hook_irq, . - hook_irq
