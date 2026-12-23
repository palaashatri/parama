/* ARM64 entry and fault vectors.
 *
 * Limine (base revision 6) enters at EL1, or at EL2 with VHE. With VHE the
 * *_el1 names below reach the EL2 registers, so one path serves both. The MMU
 * and caches are on, interrupts are masked and SP_EL0 is selected. */
.section .text, "ax"
.global _start
_start:
    msr     spsel, #1
    adrp    x0, boot_stack_top
    add     x0, x0, :lo12:boot_stack_top
    mov     sp, x0
    adrp    x0, fault_vectors
    add     x0, x0, :lo12:fault_vectors
    msr     vbar_el1, x0
    isb
    mov     x29, xzr
    mov     x30, xzr
    b       kmain

/* Until M2 every exception is fatal: report it and stop. A separate stack is
 * used so that a fault caused by the stack itself can still be reported. */
.balign 2048
fault_vectors:
.set slot, 0
.rept 16
.balign 128
    mov     x3, #slot
    b       fault_entry
.set slot, slot + 1
.endr
fault_entry:
    adrp    x0, fault_stack_top
    add     x0, x0, :lo12:fault_stack_top
    mov     sp, x0
    mrs     x0, esr_el1
    mrs     x1, far_el1
    mrs     x2, elr_el1
    mov     x29, xzr
    b       arm64_fault

.section .bss, "aw", %nobits
.balign 16
    .skip 65536
boot_stack_top:
    .skip 16384
fault_stack_top:
