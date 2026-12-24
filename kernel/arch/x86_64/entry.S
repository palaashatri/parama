/* The entry point: onto PARAMA's own stack, then C. */
.section .text, "ax"
.global _start
_start:
    cli
    leaq    arch_boot_stack_top(%rip), %rsp
    xorl    %ebp, %ebp
    call    kmain
1:  cli
    hlt
    jmp     1b

/* For the stack fault test: never returns. */
.global arch_overflow_stack
arch_overflow_stack:
2:  pushq   $0
    jmp     2b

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
