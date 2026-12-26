/* ARM64 entry and fault vectors.
 *
 * Limine (base revision 6) enters at EL1, or at EL2 with VHE. With VHE the
 * *_el1 names below reach the EL2 registers, so one path serves both. The MMU
 * and caches are on, interrupts are masked and SP_EL0 is selected. */
.section .text, "ax"
.global _start
_start:
    msr     spsel, #1
    adrp    x0, arch_boot_stack_top
    add     x0, x0, :lo12:arch_boot_stack_top
    mov     sp, x0
    adrp    x0, fault_vectors
    add     x0, x0, :lo12:fault_vectors
    msr     vbar_el1, x0
    /* Fault entry borrows SP_EL0, unused until there are user programs, as a
     * stack that still works when the kernel's own stack does not. */
    adrp    x0, arch_fault_stack_top
    add     x0, x0, :lo12:arch_fault_stack_top
    msr     sp_el0, x0
    isb
    mov     x29, xzr
    mov     x30, xzr
    b       kmain

/* Every exception is fatal for now: save all registers on the fault stack,
 * report them and stop. */
.balign 2048
fault_vectors:
.set slot, 0
.rept 16
.balign 128
    msr     spsel, #0
    sub     sp, sp, #288
    stp     x0, x1, [sp]
    mov     x0, #slot
    b       fault_entry
.set slot, slot + 1
.endr
fault_entry:
    stp     x2, x3, [sp, #16]
    stp     x4, x5, [sp, #32]
    stp     x6, x7, [sp, #48]
    stp     x8, x9, [sp, #64]
    stp     x10, x11, [sp, #80]
    stp     x12, x13, [sp, #96]
    stp     x14, x15, [sp, #112]
    stp     x16, x17, [sp, #128]
    stp     x18, x19, [sp, #144]
    stp     x20, x21, [sp, #160]
    stp     x22, x23, [sp, #176]
    stp     x24, x25, [sp, #192]
    stp     x26, x27, [sp, #208]
    stp     x28, x29, [sp, #224]
    str     x30, [sp, #240]
    /* A synchronous fault on a guarded access below is an answer, not a crash.
     * Returning restores the stack selection along with the other state. */
    tst     x0, #3
    b.ne    fault_report
    mrs     x2, elr_el1
    adr     x1, guarded_read
    cmp     x2, x1
    adr     x1, guarded_read_failed
    b.eq    fault_return
    adr     x1, guarded_write
    cmp     x2, x1
    adr     x1, guarded_write_failed
    b.ne    fault_report
fault_return:
    msr     elr_el1, x1
    ldp     x2, x3, [sp, #16]
    ldp     x0, x1, [sp]
    add     sp, sp, #288
    eret
fault_report:
    msr     spsel, #1
    mov     x1, sp
    msr     spsel, #0
    mrs     x2, esr_el1
    stp     x1, x2, [sp, #248]
    mrs     x1, far_el1
    mrs     x2, elr_el1
    stp     x1, x2, [sp, #264]
    mrs     x1, spsr_el1
    str     x1, [sp, #280]
    mov     x1, sp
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

/* void arm64_switch_ttbr1(uint64_t new_table, uint64_t empty_table)
 *
 * Replaces the kernel half's tables the safe way: empty first, forget every
 * translation, then the new ones. It must be called at its physical address,
 * through an identity mapping in the lower half, and returns into the kernel
 * half. It touches no memory. Aligned so that it cannot cross a page. */
.section .text, "ax"
.balign 128
.global arm64_switch_ttbr1
arm64_switch_ttbr1:
    msr     ttbr1_el1, x1
    isb
    tlbi    vmalle1
    dsb     nsh
    isb
    msr     ttbr1_el1, x0
    isb
    ret

/* For the stack fault test: never returns. */
.global arch_overflow_stack
arch_overflow_stack:
1:  str     xzr, [sp, #-16]!
    b       1b

/* Both stacks, each above a page that is never mapped. */
.section .bss.stacks, "aw", %nobits
.balign 4096
.global arch_boot_stack_guard
arch_boot_stack_guard:
    .skip 4096
    .skip 65536
.global arch_boot_stack_top
arch_boot_stack_top:
.global arch_fault_stack_guard
arch_fault_stack_guard:
    .skip 4096
    .skip 16384
.global arch_fault_stack_top
arch_fault_stack_top:
