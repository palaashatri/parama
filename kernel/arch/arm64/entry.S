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
    /* A synchronous fault on a guarded access below is an answer, not a crash. */
    tst     x3, #3
    b.ne    fault_report
    mrs     x2, elr_el1
    adr     x0, guarded_read
    cmp     x2, x0
    adr     x0, guarded_read_failed
    b.eq    fault_return
    adr     x0, guarded_write
    cmp     x2, x0
    adr     x0, guarded_write_failed
    b.ne    fault_report
fault_return:
    msr     elr_el1, x0
    eret
fault_report:
    adrp    x0, fault_stack_top
    add     x0, x0, :lo12:fault_stack_top
    mov     sp, x0
    mrs     x0, esr_el1
    mrs     x1, far_el1
    mrs     x2, elr_el1
    mov     x29, xzr
    b       arm64_fault

/* bool arm64_read32(uint64_t address, uint32_t *value): false, with *value left
 * alone, if the read faults. An access error that hardware reports late, as an
 * SError, is not caught. */
.global arm64_read32
arm64_read32:
guarded_read:
    ldr     w2, [x0]
    dsb     sy
    str     w2, [x1]
    mov     w0, #1
    ret
guarded_read_failed:
    mov     w0, #0
    ret

/* bool arm64_can_write32(uint64_t address, uint32_t value): the same for a write. */
.global arm64_can_write32
arm64_can_write32:
guarded_write:
    str     w1, [x0]
    dsb     sy
    mov     w0, #1
    ret
guarded_write_failed:
    mov     w0, #0
    ret

.section .bss, "aw", %nobits
.balign 16
    .skip 65536
boot_stack_top:
    .skip 16384
fault_stack_top:
