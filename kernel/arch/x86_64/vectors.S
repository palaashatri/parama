/* One entry for each of the 256 interrupt vectors, 16 bytes apart, so that
 * entry N is at x86_vectors + 16 * N. The CPU pushes an error code for some
 * vectors only; the others push a zero, so the saved frame is always the same. */
.section .text, "ax"
.balign 16
.global x86_vectors
x86_vectors:
.set vector, 0
.rept 256
.balign 16
.if !(vector == 8 || (vector >= 10 && vector <= 14) || vector == 17 || vector == 21 || vector == 29 || vector == 30)
    pushq   $0
.endif
    pushq   $vector
    jmp     x86_trap_entry
.set vector, vector + 1
.endr

/* Every one is fatal for now: save the registers, report, stop. */
x86_trap_entry:
    pushq   %rax
    pushq   %rbx
    pushq   %rcx
    pushq   %rdx
    pushq   %rsi
    pushq   %rdi
    pushq   %rbp
    pushq   %r8
    pushq   %r9
    pushq   %r10
    pushq   %r11
    pushq   %r12
    pushq   %r13
    pushq   %r14
    pushq   %r15
    cld
    movq    %rsp, %rdi
    call    x86_trap
1:  cli
    hlt
    jmp     1b

/* void x86_load_tables(const void *gdt_pointer, const void *idt_pointer):
 * code selector 0x08, data selector 0x10, task state selector 0x18. */
.global x86_load_tables
x86_load_tables:
    lgdt    (%rdi)
    lidt    (%rsi)
    pushq   $0x08
    leaq    1f(%rip), %rax
    pushq   %rax
    lretq
1:  movw    $0x10, %ax
    movw    %ax, %ds
    movw    %ax, %es
    movw    %ax, %ss
    xorl    %eax, %eax
    movw    %ax, %fs
    movw    %ax, %gs
    movw    $0x18, %ax
    ltr     %ax
    ret
